#!/usr/bin/env python3
"""Rank normalized viewer silhouettes against isolated picker thumbnails.

This is an angle/shape candidate aid only. It normalizes the two silhouettes
independently and ignores projection scale, lighting, depth, rasterization,
and runtime DAT selection; its scores must not be treated as pixel parity.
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
    a = left.tobytes()
    b = right.tobytes()
    intersection = sum(1 for x, y in zip(a, b, strict=True) if x and y)
    union = sum(1 for x, y in zip(a, b, strict=True) if x or y)
    return intersection / union if union else 0.0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--original-image", action="append", required=True, metavar="LABEL=PATH",
        help="isolated game's 1024x768 screenshot; may be supplied more than once",
    )
    parser.add_argument(
        "--candidate", action="append", required=True, metavar="VARIANT=DIR",
        help="viewer angle-sweep directory; may be supplied more than once",
    )
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()

    originals = [parse_labeled_path(value, "=") for value in args.original_image]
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
            frames.append({
                "path": path,
                "angle_degrees": int(match.group(1)),
                "mask": normalize_mask(viewer_mask(path)),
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
        target = normalize_mask(picker_mask(path))
        for candidate in candidate_frames:
            ranked = []
            for frame in candidate["frames"]:
                ranked.append({
                    "angle_degrees": frame["angle_degrees"],
                    "candidate_capture": frame["path"].name,
                    "silhouette_iou": round(iou(target, frame["mask"]), 6),
                })
            ranked.sort(key=lambda item: (-item["silhouette_iou"], item["angle_degrees"]))
            comparisons.append({
                "original_label": label,
                "original_capture": str(path),
                "candidate_variant": candidate["variant"],
                "candidate_directory": candidate["directory"],
                "best_matches": ranked[:5],
            })

    result = {
        "schema_version": 1,
        "metric": "intersection-over-union of independently normalized binary silhouettes",
        "comparison_status": "qualitative_only",
        "limitations": [
            "Projection, physical scale, viewport position, lighting, depth rules, and rasterization are not matched.",
            "The original selected DAT variant is not read from runtime state.",
            "The scores rank angle and shape candidates and do not establish pixel parity.",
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
