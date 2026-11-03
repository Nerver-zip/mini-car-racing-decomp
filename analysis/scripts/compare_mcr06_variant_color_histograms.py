#!/usr/bin/env python3
"""Rank DAT variant livery candidates by color only against isolated picker crops.

This exploratory comparison does not measure geometry, camera, lighting,
texture placement, or pixel parity. A top-ranked variant is a color candidate,
not proof of the live DAT selection.
"""

from __future__ import annotations

import argparse
import json
import math
from pathlib import Path

from PIL import Image, ImageChops


PICKER_CROP = (416, 242, 584, 326)
VIEWER_SIZE = (600, 600)
METRICS = (
    {"name": "h18_s45_v28", "hue_bins": 18, "minimum_saturation": 45, "minimum_value": 28},
    {"name": "h36_s45_v28", "hue_bins": 36, "minimum_saturation": 45, "minimum_value": 28},
    {"name": "h24_s65_v32", "hue_bins": 24, "minimum_saturation": 65, "minimum_value": 32},
    {"name": "h36_s80_v40", "hue_bins": 36, "minimum_saturation": 80, "minimum_value": 40},
)


def open_picker_crop(path: Path) -> Image.Image:
    with Image.open(path) as source:
        image = source.convert("RGB")
    if image.width < 640 or image.height < 480:
        raise ValueError(f"picker capture is smaller than 640x480: {path}")
    return image.crop(PICKER_CROP)


def open_viewer_vehicle(path: Path) -> tuple[Image.Image, tuple[int, int, int, int]]:
    with Image.open(path) as source:
        image = source.convert("RGB")
    if image.width < VIEWER_SIZE[0] or image.height < VIEWER_SIZE[1]:
        raise ValueError(f"viewer capture is smaller than 600x600: {path}")
    viewport = image.crop((0, 0, *VIEWER_SIZE))
    background = Image.new("RGB", viewport.size, viewport.getpixel((0, 0)))
    difference = ImageChops.difference(viewport, background).convert("L")
    bounds = difference.point(lambda value: 255 if value > 20 else 0).getbbox()
    if bounds is None:
        raise ValueError(f"viewer capture contains no visible vehicle: {path}")
    return viewport.crop(bounds), bounds


def normalized_hue_histogram(
    image: Image.Image,
    *,
    hue_bins: int,
    minimum_saturation: int,
    minimum_value: int,
) -> tuple[list[float], int]:
    hsv = image.convert("HSV")
    hue = hsv.getchannel(0)
    saturation = hsv.getchannel(1)
    value = hsv.getchannel(2)
    saturation_mask = saturation.point(
        lambda channel: 255 if channel >= minimum_saturation else 0
    ).convert("1")
    value_mask = value.point(
        lambda channel: 255 if channel >= minimum_value else 0
    ).convert("1")
    mask = ImageChops.logical_and(saturation_mask, value_mask)
    exact_histogram = hue.histogram(mask=mask)
    coarse = [0] * hue_bins
    for exact_hue, count in enumerate(exact_histogram):
        coarse[exact_hue * hue_bins // 256] += count
    total = sum(coarse)
    if total == 0:
        raise ValueError("image has no pixels above the selected saturation/value thresholds")
    return [count / total for count in coarse], total


def jensen_shannon_divergence(left: list[float], right: list[float]) -> float:
    midpoint = [(a + b) / 2.0 for a, b in zip(left, right, strict=True)]

    def divergence(distribution: list[float]) -> float:
        return math.fsum(
            probability * math.log2(probability / mean)
            for probability, mean in zip(distribution, midpoint, strict=True)
            if probability > 0.0
        )

    return (divergence(left) + divergence(right)) / 2.0


def parse_capture(value: str) -> tuple[int, Path]:
    model_text, separator, path_text = value.partition("=")
    if not separator or not path_text:
        raise argparse.ArgumentTypeError("capture must use MODEL=PATH form")
    try:
        model = int(model_text)
    except ValueError as error:
        raise argparse.ArgumentTypeError("capture model must be an integer") from error
    if not 0 <= model < 8:
        raise argparse.ArgumentTypeError("capture model must be between 0 and 7")
    path = Path(path_text)
    if not path.is_file():
        raise argparse.ArgumentTypeError(f"picker capture does not exist: {path}")
    return model, path


def compare(
    captures: dict[int, Path],
    viewer_dir: Path,
    first_dat_ids: tuple[int, ...],
    models: tuple[int, ...] = tuple(range(8)),
) -> dict[str, object]:
    rows = []
    for model in models:
        capture_path = captures[model]
        picker = open_picker_crop(capture_path)
        viewer_images = []
        viewer_bounds = []
        for variant in range(13):
            dat_id = first_dat_ids[model] + variant
            path = viewer_dir / f"model-{model}-variant-{variant}-dat-{dat_id}.ppm"
            if not path.is_file():
                raise FileNotFoundError(f"missing viewer capture: {path}")
            image, bounds = open_viewer_vehicle(path)
            viewer_images.append(image)
            viewer_bounds.append(bounds)

        metric_results = {}
        for metric in METRICS:
            kwargs = {
                "hue_bins": metric["hue_bins"],
                "minimum_saturation": metric["minimum_saturation"],
                "minimum_value": metric["minimum_value"],
            }
            picker_histogram, picker_pixels = normalized_hue_histogram(picker, **kwargs)
            scores = []
            for variant, image in enumerate(viewer_images):
                viewer_histogram, viewer_pixels = normalized_hue_histogram(image, **kwargs)
                scores.append({
                    "variant": variant,
                    "dat_id": first_dat_ids[model] + variant,
                    "jensen_shannon_divergence": round(
                        jensen_shannon_divergence(picker_histogram, viewer_histogram), 8
                    ),
                    "picker_color_pixels": picker_pixels,
                    "viewer_color_pixels": viewer_pixels,
                    "viewer_bounds": viewer_bounds[variant],
                })
            scores.sort(key=lambda item: (item["jensen_shannon_divergence"], item["variant"]))
            metric_results[metric["name"]] = {
                "settings": metric,
                "ranked_variants": scores,
            }
        rows.append({
            "model_index": model,
            "picker_capture": capture_path.as_posix(),
            "picker_crop": PICKER_CROP,
            "metric_results": metric_results,
        })

    return {
        "schema_version": 1,
        "comparison_type": "exploratory_color_only_candidate_ranking",
        "reference_executable_sha256": "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af",
        "viewer_capture_directory": viewer_dir.as_posix(),
        "method": (
            "Crop the 168x84 picker thumbnail. For each viewer PPM, isolate the vehicle "
            "inside the 600x600 viewport using the existing >20 grayscale-difference "
            "threshold. Compare normalized hue histograms over pixels meeting the "
            "metric's saturation and value thresholds with Jensen-Shannon divergence. "
            "This does not compare shape, texture position, camera, lighting, scale, "
            "selected runtime DAT, or pixel parity."
        ),
        "metrics": list(METRICS),
        "rows": rows,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--capture", action="append", type=parse_capture, required=True)
    parser.add_argument("--viewer-dir", type=Path, required=True)
    parser.add_argument("--first-dat-ids", type=int, nargs=8,
                        default=(266, 279, 253, 292, 305, 344, 318, 331))
    parser.add_argument(
        "--allow-subset",
        action="store_true",
        help="compare only the model rows supplied with --capture",
    )
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if not args.viewer_dir.is_dir():
        parser.error(f"viewer capture directory does not exist: {args.viewer_dir}")
    captures = {}
    for model, path in args.capture:
        if model in captures:
            parser.error(f"more than one picker capture was provided for model {model}")
        captures[model] = path
    if not captures:
        parser.error("provide at least one isolated picker capture")
    if not args.allow_subset and set(captures) != set(range(8)):
        parser.error("provide exactly one isolated picker capture for each model 0 through 7")
    result = compare(
        captures,
        args.viewer_dir,
        tuple(args.first_dat_ids),
        tuple(sorted(captures)),
    )
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    for row in result["rows"]:
        winners = []
        for name, values in row["metric_results"].items():
            best = values["ranked_variants"][0]
            winners.append(f"{name}=v{best['variant']}")
        print(f"model {row['model_index']}: " + ", ".join(winners))
    print(f"wrote color-only candidate report: {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
