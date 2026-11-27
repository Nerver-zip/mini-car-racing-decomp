#!/usr/bin/env python3
"""Compare aligned original and native frontend captures in an explicit region."""

import argparse
import json
from pathlib import Path

from PIL import Image, ImageChops, ImageEnhance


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
    total_error = exact = within_one = exact_rgb565 = exceeding = 0
    original_bytes = frames[0].tobytes()
    native_bytes = frames[1].tobytes()
    for offset in range(0, len(original_bytes), 3):
        differences = [abs(original_bytes[offset + i] - native_bytes[offset + i])
                       for i in range(3)]
        total_error += sum(differences)
        exact += max(differences) == 0
        within_one += max(differences) <= 1
        exceeding += max(differences) > args.threshold
        left = original_bytes[offset:offset + 3]
        right = native_bytes[offset:offset + 3]
        exact_rgb565 += (left[0] >> 3, left[1] >> 2, left[2] >> 3) == (
            right[0] >> 3, right[1] >> 2, right[2] >> 3)
    pixels = width * height
    print(f"region: ({x}, {y}) {width}x{height}; pixels: {pixels}")
    print(f"mean absolute RGB error: {total_error / (pixels * 3):.6f}")
    print(f"exact RGB pixels: {exact}/{pixels} ({100 * exact / pixels:.3f}%)")
    print(f"within one level per channel: {within_one}/{pixels} "
          f"({100 * within_one / pixels:.3f}%)")
    print(f"exact RGB565 pixels: {exact_rgb565}/{pixels} "
          f"({100 * exact_rgb565 / pixels:.3f}%)")
    print(f"pixels exceeding {args.threshold}: {exceeding}/{pixels} "
          f"({100 * exceeding / pixels:.3f}%)")
    if args.output_dir:
        raw_root = (Path(__file__).resolve().parents[2] / "analysis/raw").resolve()
        destination = args.output_dir.resolve()
        if not destination.is_relative_to(raw_root):
            parser.error("output directory must be under ignored analysis/raw")
        destination.mkdir(parents=True, exist_ok=True)
        difference = ImageChops.difference(*frames)
        frames[0].save(destination / "original.png")
        frames[1].save(destination / "native.png")
        ImageEnhance.Brightness(difference).enhance(4).save(destination / "difference-x4.png")
        comparison = Image.new("RGB", (width * 3, height))
        comparison.paste(frames[0], (0, 0))
        comparison.paste(frames[1], (width, 0))
        comparison.paste(ImageEnhance.Brightness(difference).enhance(4), (width * 2, 0))
        comparison.save(destination / "triptych.png")
        report = {"original": str(args.original), "native": str(args.native),
                  "region": [x, y, width, height], "pixels": pixels,
                  "mean_absolute_rgb_error": total_error / (pixels * 3),
                  "exact_rgb": exact, "within_one_per_channel": within_one,
                  "exact_rgb565": exact_rgb565,
                  "threshold": args.threshold, "pixels_exceeding_threshold": exceeding,
                  "rgb_difference_bbox_in_region": difference.getbbox(),
                  "difference_multiplier": 4}
        (destination / "report.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
