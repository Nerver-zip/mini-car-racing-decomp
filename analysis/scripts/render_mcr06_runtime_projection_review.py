#!/usr/bin/env python3
"""Assemble pose-matched silhouette overlays for picker rows 3-5."""

from __future__ import annotations

import argparse
import json
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


REPO = Path(__file__).resolve().parents[2]
REPORTS = {
    3: "mcr06-picker-runtime-fit-row3-coarse-20261102.json",
    4: "mcr06-picker-runtime-fit-row4-20261102.json",
    5: "mcr06-picker-runtime-fit-row5-20261102.json",
}
OVERLAYS = {
    3: "mcr06-picker-runtime-fit-row3-coarse-20261102.png",
    4: "mcr06-picker-runtime-fit-row4-20261102.png",
    5: "mcr06-picker-runtime-fit-row5-20261102.png",
}
LABELS = {3: "Kleinlaster", 4: "Transporter", 5: "Multi"}
MARGIN = 24
ROW_GAP = 16


def load_font(size: int, bold: bool = False):
    names = (
        ("DejaVuSans-Bold.ttf", "LiberationSans-Bold.ttf")
        if bold
        else ("DejaVuSans.ttf", "LiberationSans-Regular.ttf")
    )
    for directory in (
        Path("/usr/share/fonts/truetype/dejavu"),
        Path("/usr/share/fonts/truetype/liberation2"),
    ):
        for name in names:
            candidate = directory / name
            if candidate.is_file():
                return ImageFont.truetype(str(candidate), size)
    return ImageFont.load_default()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--probe-json", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()

    probe = json.loads(args.probe_json.read_text(encoding="utf-8"))
    captures = {int(item["expected_row"]): item for item in probe.get("captures", [])}
    if not all(row in captures for row in LABELS):
        raise SystemExit("probe report is missing one of rows 3-5")

    overlays = {
        row: Image.open(REPO / "analysis/raw" / OVERLAYS[row]).convert("RGB")
        for row in LABELS
    }
    overlay_size = overlays[3].size
    if any(overlay.size != overlay_size for overlay in overlays.values()):
        raise SystemExit("projection overlays have inconsistent dimensions")
    overlay_width, overlay_height = overlay_size
    height = 82 + 3 * (30 + overlay_height + ROW_GAP) + 62
    sheet = Image.new("RGB", (MARGIN * 2 + overlay_width, height), (15, 23, 42))
    draw = ImageDraw.Draw(sheet)
    title_font = load_font(24, bold=True)
    row_font = load_font(16, bold=True)
    detail_font = load_font(12)
    foot_font = load_font(12)
    draw.text((MARGIN, 16), "Picker projection review at live sampled poses", font=title_font, fill=(241, 245, 249))
    draw.text(
        (MARGIN, 50),
        "Rows 3-5 | original screenshots versus variant-8 viewer silhouettes",
        font=detail_font,
        fill=(189, 199, 214),
    )

    for index, row in enumerate((3, 4, 5)):
        item = captures[row]
        state = item["renderer_state"]
        if state.get("exact_variant_matches_all_textures") != [8]:
            raise SystemExit(f"row {row} has no exact live variant-8 material match")
        report = json.loads((REPO / "analysis/raw" / REPORTS[row]).read_text(encoding="utf-8"))
        candidates = {int(candidate["variant_index"]): candidate for candidate in report["candidates"]}
        zero = candidates[0]["pose_window_best"]
        eight = candidates[8]
        fit = eight.get("local_fit")
        if fit is None:
            raise SystemExit(f"row {row} has no variant-8 local fit")
        angles = f"runtime yaw {state['angle_modulo_360']} deg | near poses v0 {zero['sweep_yaw_degrees']} deg, v8 {eight['pose_window_best']['sweep_yaw_degrees']} deg"
        metrics = (
            f"near-pose shape IoU v0 {zero['normalized_shape_iou']:.3f} | "
            f"v8 {eight['pose_window_best']['normalized_shape_iou']:.3f} | "
            f"v8 screen fit {fit['iou']:.3f} (delta {fit['delta_from_unit_projection']:+.3f})"
        )
        y = 82 + index * (30 + overlay_height + ROW_GAP)
        draw.text((MARGIN, y), f"Row {row} | {LABELS[row]} | variant 8 exact across all textures", font=row_font, fill=(241, 245, 249))
        draw.text((MARGIN, y + 17), angles + " | " + metrics, font=detail_font, fill=(189, 199, 214))
        sheet.paste(overlays[row], (MARGIN, y + 30))

    footer_y = height - 48
    draw.text(
        (MARGIN, footer_y),
        "Scale search 0.75-1.25 by 0.01; translation +/-8 px; yaw window +/-2 deg. Coral reference, cyan viewer, white overlap.",
        font=foot_font,
        fill=(226, 232, 240),
    )
    draw.text(
        (MARGIN, footer_y + 20),
        "Silhouette-only diagnostics; screenshots and memory reads were not frame-locked. No textured pixel parity claim.",
        font=detail_font,
        fill=(189, 199, 214),
    )

    output = args.output if args.output.is_absolute() else REPO / args.output
    if not output.resolve().is_relative_to((REPO / "analysis/raw").resolve()):
        raise SystemExit("output must stay under ignored analysis/raw/")
    output.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(output, optimize=True)
    print(f"wrote {output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
