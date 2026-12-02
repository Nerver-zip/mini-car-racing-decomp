#!/usr/bin/env python3
"""Compare aligned original and native frontend captures in an explicit region."""

import argparse
import json
from pathlib import Path

from PIL import Image, ImageChops, ImageEnhance


DIFFERENCE_MULTIPLIER = 4


def compare_images(original: Image.Image, native: Image.Image,
                   threshold: int = 1) -> dict:
    """Return pixel metrics for two equally sized images, without alignment."""
    if original.size != native.size:
        raise ValueError(f"image sizes differ: {original.size} and {native.size}")
    original = original.convert("RGB")
    native = native.convert("RGB")
    pixels = original.width * original.height
    difference = ImageChops.difference(original, native)
    total_error = sum(level % 256 * count
                      for level, count in enumerate(difference.histogram()))
    red, green, blue = difference.split()
    largest = ImageChops.lighter(ImageChops.lighter(red, green), blue).histogram()
    exact = largest[0]
    within_one = largest[0] + largest[1]
    exceeding = sum(largest[threshold + 1:])
    # Zero where a channel agrees after truncation to 5, 6, or 5 bits.
    reduced = [ImageChops.difference(left.point(lambda v, s=shift: v >> s),
                                     right.point(lambda v, s=shift: v >> s))
               for left, right, shift in zip(original.split(), native.split(), (3, 2, 3))]
    exact_rgb565 = ImageChops.lighter(ImageChops.lighter(*reduced[:2]),
                                      reduced[2]).histogram()[0]
    return {"pixels": pixels,
            "mean_absolute_rgb_error": total_error / (pixels * 3),
            "exact_rgb": exact, "within_one_per_channel": within_one,
            "exact_rgb565": exact_rgb565,
            "threshold": threshold, "pixels_exceeding_threshold": exceeding,
            "rgb_difference_bbox_in_region":
                difference.getbbox(),
            "difference_multiplier": DIFFERENCE_MULTIPLIER}


def write_comparison_images(original: Image.Image, native: Image.Image,
                            destination: Path) -> None:
    """Write original, native, amplified difference, and triptych images."""
    original = original.convert("RGB")
    native = native.convert("RGB")
    destination.mkdir(parents=True, exist_ok=True)
    difference = ImageEnhance.Brightness(
        ImageChops.difference(original, native)).enhance(DIFFERENCE_MULTIPLIER)
    original.save(destination / "original.png")
    native.save(destination / "native.png")
    difference.save(destination / "difference-x4.png")
    width, height = original.size
    comparison = Image.new("RGB", (width * 3, height))
    for index, image in enumerate((original, native, difference)):
        comparison.paste(image, (width * index, 0))
    comparison.save(destination / "triptych.png")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path)
    parser.add_argument("native", type=Path)
    parser.add_argument("--region", type=int, nargs=4, metavar=("X", "Y", "W", "H"),
                        default=(0, 0, 640, 480))
    parser.add_argument("--output-dir", type=Path,
                        help="write images and a report under ignored analysis/raw")
    parser.add_argument("--threshold", type=int, default=1,
                        help="count pixels with any RGB difference above this level")
    args = parser.parse_args()
    if not 0 <= args.threshold <= 255:
        parser.error("threshold must be between 0 and 255")
    x, y, width, height = args.region
    if x < 0 or y < 0 or width <= 0 or height <= 0:
        parser.error("region must have nonnegative origin and positive dimensions")
    frames = []
    for path in (args.original, args.native):
        image = Image.open(path).convert("RGB")
        if x + width > image.width or y + height > image.height:
            parser.error(f"region exceeds image dimensions: {path}")
        frames.append(image.crop((x, y, x + width, y + height)))
    metrics = compare_images(*frames, threshold=args.threshold)
    pixels = metrics["pixels"]

    def share(count):
        return f"{count}/{pixels} ({100 * count / pixels:.3f}%)"

    print(f"region: ({x}, {y}) {width}x{height}; pixels: {pixels}")
    print(f"mean absolute RGB error: {metrics['mean_absolute_rgb_error']:.6f}")
    print(f"exact RGB pixels: {share(metrics['exact_rgb'])}")
    print(f"within one level per channel: {share(metrics['within_one_per_channel'])}")
    print(f"exact RGB565 pixels: {share(metrics['exact_rgb565'])}")
    print(f"pixels exceeding {args.threshold}: "
          f"{share(metrics['pixels_exceeding_threshold'])}")
    if args.output_dir:
        raw_root = (Path(__file__).resolve().parents[2] / "analysis/raw").resolve()
        destination = args.output_dir.resolve()
        if not destination.is_relative_to(raw_root):
            parser.error("output directory must be under ignored analysis/raw")
        write_comparison_images(*frames, destination)
        report = {"original": str(args.original), "native": str(args.native),
                  "region": [x, y, width, height], **metrics}
        (destination / "report.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
