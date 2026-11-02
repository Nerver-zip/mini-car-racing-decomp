#!/usr/bin/env python3
"""Rank viewer silhouettes against isolated picker thumbnails.

The primary score normalizes both silhouettes independently to rank shape and
angle. A supplemental score keeps captured pixel scale and aligns bounding-box
centers without reproducing native placement. Neither score matches lighting,
depth, rasterization or runtime DAT selection, or establishes pixel parity.
"""

from __future__ import annotations

import argparse
import json
import re
from pathlib import Path

from PIL import Image, ImageChops, ImageOps


PICKER_CROP = (416, 242, 584, 326)
VIEWER_CROP = (0, 112, 960, 912)
NORMALIZED_SIZE = (168, 84)
ANGLE_RE = re.compile(r"angle-(\d{3})(?:-step-\d+)?\.png$")


def parse_labeled_path(value: str, separator: str) -> tuple[str, Path]:
    label, found, raw_path = value.partition(separator)
    if not found or not label or not raw_path:
        raise argparse.ArgumentTypeError(
            f"expected LABEL{separator}PATH, got {value!r}"
        )
    return label, Path(raw_path)


def picker_mask(path: Path) -> Image.Image:
    with Image.open(path) as source:
        image = source.convert("RGB")
        if image.width < 640 or image.height < 480:
            raise ValueError(f"picker capture is smaller than 640x480: {path}")
        crop = image.crop(PICKER_CROP)
    gray = ImageOps.grayscale(crop)
    return gray.point(lambda value: 255 if value > 16 else 0, mode="1").convert("L")


def viewer_mask(path: Path) -> Image.Image:
    with Image.open(path) as source:
        image = source.convert("RGB")
        if image.width < 960 or image.height < 912:
            raise ValueError(f"viewer capture is smaller than the 960x912 scene area: {path}")
        crop = image.crop(VIEWER_CROP)
    background = crop.getpixel((0, 0))
    difference = ImageChops.difference(crop, Image.new("RGB", crop.size, background))
    gray = ImageOps.grayscale(difference)
    return gray.point(lambda value: 255 if value > 18 else 0, mode="1").convert("L")


def normalize_mask(mask: Image.Image) -> Image.Image:
    bounds = mask.getbbox()
    if bounds is None:
        raise ValueError("capture has no visible silhouette after background masking")
    silhouette = mask.crop(bounds)
    scale = min(
        NORMALIZED_SIZE[0] / silhouette.width,
        NORMALIZED_SIZE[1] / silhouette.height,
    )
    size = (
        max(1, round(silhouette.width * scale)),
        max(1, round(silhouette.height * scale)),
    )
    fitted = silhouette.resize(size, Image.Resampling.NEAREST)
    canvas = Image.new("L", NORMALIZED_SIZE, 0)
    canvas.paste(
        fitted,
        ((NORMALIZED_SIZE[0] - size[0]) // 2,
         (NORMALIZED_SIZE[1] - size[1]) // 2),
    )
    return canvas


def iou(left: Image.Image, right: Image.Image) -> float:
    intersection = sum(ImageChops.multiply(left, right).histogram()[1:])
    union = sum(ImageChops.lighter(left, right).histogram()[1:])
    return intersection / union if union else 0.0


def scale_preserving_fit(
    target: Image.Image,
    candidate: Image.Image,
    target_view_offset: tuple[float, float],
    candidate_view_offset: tuple[float, float],
) -> dict[str, float]:
    """Center candidate boxes without resizing and compare at captured pixel scale."""
    target_bounds = target.getbbox()
    candidate_bounds = candidate.getbbox()
    if target_bounds is None or candidate_bounds is None:
        raise ValueError("cannot compare an empty picker or viewer silhouette")
    target_box = target.crop(target_bounds)
    candidate_box = candidate.crop(candidate_bounds)
    target_center = (
        (target_bounds[0] + target_bounds[2] - 1) / 2,
        (target_bounds[1] + target_bounds[3] - 1) / 2,
    )
    left = round(target_center[0] - (candidate_box.width - 1) / 2)
    top = round(target_center[1] - (candidate_box.height - 1) / 2)
    placed = Image.new("L", target.size, 0)
    placed.paste(candidate_box, (left, top))
    return {
        "scale_preserving_iou": round(iou(target, placed), 6),
        "bbox_width_ratio": round(target_box.width / candidate_box.width, 6),
        "bbox_height_ratio": round(target_box.height / candidate_box.height, 6),
        "required_center_shift_x_px": round(target_view_offset[0] - candidate_view_offset[0], 3),
        "required_center_shift_y_px": round(target_view_offset[1] - candidate_view_offset[1], 3),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--original-image", action="append", required=True, metavar="LABEL=PATH",
        help="isolated game's 1024x768 screenshot; may be supplied more than once",
    )
    parser.add_argument(
        "--candidate", action="append", default=[], metavar="VARIANT=DIR",
        help="viewer angle-sweep directory; may be supplied more than once",
    )
    parser.add_argument(
        "--candidate-source-report", type=Path,
        help="reuse candidate variants and sweep directories from a prior score report",
    )
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()

    originals = [parse_labeled_path(value, "=") for value in args.original_image]
    if bool(args.candidate) == (args.candidate_source_report is not None):
        parser.error("supply either --candidate or --candidate-source-report")
    if args.candidate_source_report is not None:
        source = json.loads(args.candidate_source_report.read_text(encoding="utf-8"))
        source_comparisons = source.get("comparisons")
        if not isinstance(source_comparisons, list):
            parser.error("candidate source report has no comparison list")
        source_candidates: dict[str, str] = {}
        for row in source_comparisons:
            variant = str(row.get("candidate_variant"))
            directory = str(row.get("candidate_directory"))
            if variant in source_candidates and source_candidates[variant] != directory:
                parser.error("candidate source report maps a variant to multiple directories")
            source_candidates[variant] = directory
        if len(source_candidates) != 8:
            parser.error("candidate source report must contain eight candidate sweeps")
        candidates = [(variant, Path(directory))
                      for variant, directory in sorted(source_candidates.items())]
    else:
        candidates = [parse_labeled_path(value, "=") for value in args.candidate]
    candidate_frames: list[dict[str, object]] = []
    for variant, directory in candidates:
        if not directory.is_dir():
            raise SystemExit(f"candidate directory does not exist: {directory}")
        frames = []
        for path in sorted(directory.glob("angle-*.png")):
            match = ANGLE_RE.search(path.name)
            if match is None:
                continue
            scene_mask = viewer_mask(path)
            bounds = scene_mask.getbbox()
            if bounds is None:
                continue
            center_x = (bounds[0] + bounds[2] - 1) / 2
            center_y = (bounds[1] + bounds[3] - 1) / 2
            frames.append({
                "path": path,
                "angle_degrees": int(match.group(1)),
                "mask": normalize_mask(scene_mask),
                "screen_mask": scene_mask,
                "view_center_offset": (center_x - 479.5, center_y - 399.5),
            })
        if not frames:
            raise SystemExit(f"no angle-*.png captures found in {directory}")
        candidate_frames.append({
            "variant": variant,
            "directory": str(directory),
            "frames": frames,
        })

    comparisons = []
    for label, path in originals:
        original_mask = picker_mask(path)
        target = normalize_mask(original_mask)
        target_bounds = original_mask.getbbox()
        if target_bounds is None:
            raise SystemExit(f"original capture has no vehicle silhouette: {path}")
        target_center = (
            (target_bounds[0] + target_bounds[2] - 1) / 2,
            (target_bounds[1] + target_bounds[3] - 1) / 2,
        )
        target_view_offset = (target_center[0] - 83.5, target_center[1] - 41.5)
        for candidate in candidate_frames:
            ranked = []
            for frame in candidate["frames"]:
                scale_fit = scale_preserving_fit(
                    original_mask, frame["screen_mask"],
                    target_view_offset, frame["view_center_offset"],
                )
                ranked.append({
                    "angle_degrees": frame["angle_degrees"],
                    "candidate_capture": frame["path"].name,
                    "silhouette_iou": round(iou(target, frame["mask"]), 6),
                    **scale_fit,
                })
            ranked.sort(key=lambda item: (-item["silhouette_iou"], item["angle_degrees"]))
            scale_ranked = sorted(
                ranked,
                key=lambda item: (-item["scale_preserving_iou"], item["angle_degrees"]),
            )
            comparisons.append({
                "original_label": label,
                "original_capture": str(path),
                "candidate_variant": candidate["variant"],
                "candidate_directory": candidate["directory"],
                "best_matches": ranked[:5],
                "best_scale_preserving_matches": scale_ranked[:5],
            })

    result = {
        "schema_version": 1,
        "metric": "intersection-over-union of independently normalized binary silhouettes",
        "supplemental_metric": "intersection-over-union at captured viewer pixel scale after bounding-box center alignment",
        "comparison_status": "qualitative_only",
        "limitations": [
            "Projection, physical scale, viewport position, lighting, depth rules, and rasterization are not matched.",
            "The original selected DAT variant is not read from runtime state.",
            "The scores rank angle and shape candidates and do not establish pixel parity.",
            "Scale-preserving IoU centers each candidate silhouette on the original vehicle box without resizing; its translation shift is reported separately and does not reproduce native picker placement.",
        ],
        "comparisons": comparisons,
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    for comparison in comparisons:
        best = comparison["best_matches"][0]
        print(
            f"{comparison['original_label']}\tvariant {comparison['candidate_variant']}\t"
            f"angle {best['angle_degrees']}\tIoU {best['silhouette_iou']:.3f}"
        )
    print(f"wrote qualitative angle ranking: {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
