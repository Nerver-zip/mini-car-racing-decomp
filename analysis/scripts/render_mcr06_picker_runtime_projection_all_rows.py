#!/usr/bin/env python3
"""Compare all eight live picker references with bounded variant-8 silhouettes."""

from __future__ import annotations

import argparse
import hashlib
import json
import re
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

from calibrate_mcr06_picker_projection import load_frame, projection
from score_mcr06_picker_single_fit import mask_overlay
from score_mcr06_picker_silhouette import iou, picker_mask


REPO = Path(__file__).resolve().parents[2]
REPORT_NAMES = {
    row: f"mcr06-picker-runtime-fit-row{row}-20261102.json" for row in range(8)
}
REPORT_NAMES[3] = "mcr06-picker-runtime-fit-row3-coarse-20261102.json"
LABELS = {
    0: "Micro",
    1: "Kleinwagen",
    2: "Straßenkreuzer",
    3: "Kleinlaster",
    4: "Transporter",
    5: "Multi",
    6: "Meloreas",
    7: "Hengst",
}
ANGLE_RE = re.compile(r"angle-(\d{3})(?:-step-\d+)?\.png$")
MARGIN = 20
CARD_W = 538
CARD_H = 220
COL_GAP = 20
ROW_GAP = 14
PANEL_SIZE = (252, 126)


def font(size: int, bold: bool = False) -> ImageFont.ImageFont:
    name = "DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf"
    candidate = Path("/usr/share/fonts/truetype/dejavu") / name
    if candidate.is_file():
        return ImageFont.truetype(str(candidate), size)
    return ImageFont.load_default()


def report_for(row: int) -> dict[str, object]:
    path = REPO / "analysis/raw" / REPORT_NAMES[row]
    return json.loads(path.read_text(encoding="utf-8"))


def source_frame(directory: Path, yaw: int, reference: Image.Image, fit: dict[str, object]):
    matches = sorted(path for path in directory.glob(f"angle-{yaw:03d}*.png") if ANGLE_RE.search(path.name))
    if not matches:
        raise ValueError(f"no viewer capture at yaw {yaw} in {directory}")
    scale = float(fit["uniform_scale"])
    dx = float(fit["translation_x_px"])
    dy = float(fit["translation_y_px"])
    for path in matches:
        frame = load_frame(path)
        score = iou(reference, projection(frame, scale, dx, dy))
        if round(score, 6) == round(float(fit["iou"]), 6):
            return frame
    raise ValueError(f"no yaw-{yaw} viewer capture reproduces the recorded fit score in {directory}")


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--probe-json", required=True, type=Path)
    parser.add_argument(
        "--output",
        type=Path,
        default=REPO / "analysis/raw/mcr06-picker-runtime-projection-all-rows-20261102.png",
    )
    args = parser.parse_args()

    probe_path = args.probe_json.resolve()
    probe = json.loads(probe_path.read_text(encoding="utf-8"))
    run_dir = Path(probe["run_dir"])
    captures = {int(item["expected_row"]): item for item in probe.get("captures", [])}
    if set(captures) != set(range(8)):
        raise SystemExit("probe report must contain exactly one picker capture for rows 0-7")

    cards = []
    for row in range(8):
        capture = captures[row]
        state = capture["renderer_state"]
        if state.get("selected_row") != row or state.get("exact_variant_matches_all_textures") != [8]:
            raise SystemExit(f"row {row} does not have a direct live variant-8 material match")

        report = report_for(row)
        candidates = {int(item["variant_index"]): item for item in report["candidates"]}
        zero = candidates[0]
        eight = candidates[8]
        fit = eight.get("local_fit")
        if fit is None:
            raise SystemExit(f"row {row} has no bounded variant-8 fit")
        directory = Path(eight["candidate_directory"])
        if not directory.is_absolute():
            directory = REPO / directory
        reference_path = run_dir / f"picker-{int(capture['second'])}s.png"
        if sha256(reference_path) != capture["screenshot_sha256"]:
            raise SystemExit(f"row {row} reference screenshot hash does not match the probe report")
        reference = picker_mask(reference_path)
        frame = source_frame(directory, int(fit["yaw_degrees"]), reference, fit)
        fitted = projection(
            frame,
            float(fit["uniform_scale"]),
            float(fit["translation_x_px"]),
            float(fit["translation_y_px"]),
        )
        original_overlay = mask_overlay(reference).resize(PANEL_SIZE, Image.Resampling.NEAREST)
        fit_overlay = mask_overlay(reference, fitted).resize(PANEL_SIZE, Image.Resampling.NEAREST)
        unit_iou = float(eight["unit_projection_at_pose_window_best"]["iou"])
        cards.append(
            {
                "row": row,
                "label": LABELS[row],
                "dat_id": int(probe["model_dat_ids_by_row"][str(row)][8]),
                "runtime_yaw": int(state["angle_modulo_360"]),
                "shape_v0": float(zero["pose_window_best"]["normalized_shape_iou"]),
                "shape_v8": float(eight["pose_window_best"]["normalized_shape_iou"]),
                "unit_iou": unit_iou,
                "fit_iou": float(fit["iou"]),
                "fit_delta": float(fit["delta_from_unit_projection"]),
                "original_overlay": original_overlay,
                "fit_overlay": fit_overlay,
            }
        )

    width = MARGIN * 2 + CARD_W * 2 + COL_GAP
    header_h = 84
    footer_h = 54
    height = header_h + CARD_H * 4 + ROW_GAP * 3 + footer_h
    sheet = Image.new("RGB", (width, height), (15, 23, 42))
    draw = ImageDraw.Draw(sheet)
    draw.text((MARGIN, 14), "Runtime picker projection review: all eight rows", font=font(24, True), fill=(241, 245, 249))
    draw.text(
        (MARGIN, 50),
        "Original-game silhouette references versus the runtime-selected variant-8 bounded screen fits",
        font=font(12),
        fill=(189, 199, 214),
    )

    for index, item in enumerate(cards):
        col = index % 2
        row_index = index // 2
        x = MARGIN + col * (CARD_W + COL_GAP)
        y = header_h + row_index * (CARD_H + ROW_GAP)
        draw.rounded_rectangle(
            (x, y, x + CARD_W, y + CARD_H),
            radius=8,
            fill=(31, 41, 55),
            outline=(71, 85, 105),
            width=2,
        )
        draw.text(
            (x + 12, y + 8),
            f"Row {item['row']} | {item['label']} | DAT {item['dat_id']} / variant 8 exact",
            font=font(14, True),
            fill=(241, 245, 249),
        )
        draw.text(
            (x + 12, y + 30),
            f"Runtime yaw {item['runtime_yaw']}° | nearest shape IoU v0 {item['shape_v0']:.3f} / v8 {item['shape_v8']:.3f}",
            font=font(11),
            fill=(226, 232, 240),
        )
        draw.text(
            (x + 12, y + 47),
            f"Variant-8 unit → fit IoU {item['unit_iou']:.3f} → {item['fit_iou']:.3f} ({item['fit_delta']:+.3f})",
            font=font(11),
            fill=(226, 232, 240),
        )
        panel_y = y + 68
        sheet.paste(item["original_overlay"], (x + 10, panel_y))
        sheet.paste(item["fit_overlay"], (x + 276, panel_y))
        draw.text((x + 10, y + 198), "Original reference", font=font(10), fill=(189, 199, 214))
        draw.text((x + 276, y + 198), "Variant-8 local screen fit", font=font(10), fill=(189, 199, 214))

    footer_y = height - 43
    draw.text(
        (MARGIN, footer_y),
        "Coral: reference only   Cyan: viewer only   White: overlap. Fits search scale 0.75–1.25 and translation ±8 px.",
        font=font(11),
        fill=(226, 232, 240),
    )
    draw.text(
        (MARGIN, footer_y + 18),
        "Silhouette-only diagnostics; state reads followed screenshot stabilization. No textured pixel or native-camera parity claim.",
        font=font(11),
        fill=(189, 199, 214),
    )

    output = args.output if args.output.is_absolute() else REPO / args.output
    if not output.resolve().is_relative_to((REPO / "analysis/raw").resolve()):
        raise SystemExit("output must remain under ignored analysis/raw/")
    output.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(output, format="PNG", optimize=True)
    print(f"output={output}")
    print(f"dimensions={sheet.width}x{sheet.height}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
