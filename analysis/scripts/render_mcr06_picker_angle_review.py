#!/usr/bin/env python3
"""Render original picker thumbnails beside their best normalized angle candidates."""

from __future__ import annotations

import argparse
import json
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFont


PICKER_CROP = (416, 242, 584, 326)
VIEWER_CROP = (0, 112, 960, 912)
TILE_SIZE = (280, 140)
CELL_WIDTH = 330
CELL_HEIGHT = 204
BACKGROUND = (17, 24, 39)
CARD = (31, 41, 55)
BORDER = (71, 85, 105)
TEXT = (241, 245, 249)
MUTED = (189, 199, 214)


def font(size: int, bold: bool = False) -> ImageFont.FreeTypeFont | ImageFont.ImageFont:
    candidates = (
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
        if bold else "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf"
        if bold else "/usr/share/fonts/TTF/DejaVuSans.ttf",
    )
    for candidate in candidates:
        if Path(candidate).is_file():
            return ImageFont.truetype(candidate, size)
    return ImageFont.load_default()


def fit_black(image: Image.Image) -> Image.Image:
    canvas = Image.new("RGB", TILE_SIZE, (0, 0, 0))
    scale = min(TILE_SIZE[0] / image.width, TILE_SIZE[1] / image.height)
    size = (max(1, round(image.width * scale)), max(1, round(image.height * scale)))
    resized = image.resize(size, Image.Resampling.LANCZOS)
    canvas.paste(resized, ((TILE_SIZE[0] - size[0]) // 2,
                           (TILE_SIZE[1] - size[1]) // 2))
    return canvas


def open_original(path: Path) -> Image.Image:
    with Image.open(path) as source:
        image = source.convert("RGB")
        if image.width < 640 or image.height < 480:
            raise ValueError(f"picker capture is smaller than 640x480: {path}")
        return fit_black(image.crop(PICKER_CROP))


def open_viewer(path: Path) -> Image.Image:
    with Image.open(path) as source:
        image = source.convert("RGB")
        if image.width < 960 or image.height < 912:
            raise ValueError(f"viewer capture is smaller than 960x912: {path}")
        viewport = image.crop(VIEWER_CROP)
    background = Image.new("RGB", viewport.size, viewport.getpixel((0, 0)))
    difference = ImageChops.difference(viewport, background).convert("L")
    bounds = difference.point(lambda value: 255 if value > 18 else 0).getbbox()
    if bounds is None:
        raise ValueError(f"viewer capture has no visible vehicle: {path}")
    return fit_black(viewport.crop(bounds))


def labeled_path(value: str) -> tuple[str, Path]:
    label, separator, raw_path = value.partition("=")
    if not separator or not label or not raw_path:
        raise argparse.ArgumentTypeError(f"expected LABEL=PATH, got {value!r}")
    return label, Path(raw_path)


def compose(args: argparse.Namespace) -> Path:
    score_report = json.loads(args.scores.read_text(encoding="utf-8"))
    original_paths = dict(labeled_path(value) for value in args.original_image)
    candidate_dirs = (
        dict(labeled_path(value) for value in args.candidate)
        if args.candidate else None
    )
    comparisons = score_report["comparisons"]
    rows = []
    for label, original_path in original_paths.items():
        candidates = {item["candidate_variant"]: item for item in comparisons
                      if item["original_label"] == label}
        if not candidates:
            raise ValueError(f"no silhouette scores for original label {label!r}")
        variants = (
            list(candidate_dirs)
            if candidate_dirs is not None
            else list(candidates)
        )
        row = [
            (label, open_original(original_path), "isolated original"),
        ]
        for variant_label in variants:
            comparison = candidates.get(variant_label)
            if comparison is None:
                raise ValueError(f"no variant {variant_label!r} score for {label!r}")
            best = comparison["best_matches"][0]
            directory = (
                candidate_dirs[variant_label]
                if candidate_dirs is not None
                else Path(comparison["candidate_directory"])
            )
            capture = directory / best["candidate_capture"]
            row.append((
                f"variant {variant_label} | angle {best['angle_degrees']}°",
                open_viewer(capture),
                f"IoU {best['silhouette_iou']:.3f}",
            ))
        rows.append(row)

    columns = 1 + len(variants)
    margin = 24
    top = 100
    footer = 78
    canvas = Image.new(
        "RGB",
        (margin * 2 + columns * CELL_WIDTH, top + len(rows) * CELL_HEIGHT + footer),
        BACKGROUND,
    )
    draw = ImageDraw.Draw(canvas)
    title_font = font(27, True)
    label_font = font(16, True)
    note_font = font(14)
    draw.text((margin, 18), args.title, fill=TEXT, font=title_font)
    draw.text(
        (margin, 60),
        args.subtitle,
        fill=MUTED, font=note_font,
    )
    for row_index, row in enumerate(rows):
        y = top + row_index * CELL_HEIGHT
        for column_index, (label, panel, detail) in enumerate(row):
            x = margin + column_index * CELL_WIDTH
            draw.rounded_rectangle(
                (x, y, x + CELL_WIDTH - 12, y + CELL_HEIGHT - 8),
                radius=8, fill=CARD, outline=BORDER, width=2,
            )
            draw.text((x + 10, y + 8), label, fill=TEXT, font=label_font)
            draw.text((x + 10, y + 30), detail, fill=MUTED, font=note_font)
            canvas.paste(panel, (x + 10, y + 50))
    draw.text(
        (margin, canvas.height - 56),
        "Scale and framing were normalized. Projection, lighting, depth, row-run visibility,",
        fill=MUTED, font=note_font,
    )
    draw.text(
        (margin, canvas.height - 34),
        "and runtime variant remain unmatched; angle scores do not establish pixel parity.",
        fill=MUTED, font=note_font,
    )
    args.output.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(args.output)
    return args.output


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--scores", type=Path, required=True)
    parser.add_argument("--original-image", action="append", required=True, metavar="LABEL=PATH")
    parser.add_argument(
        "--candidate", action="append", metavar="VARIANT=DIR",
        help="optional shared viewer angle-sweep directory per candidate variant; "
             "otherwise each row uses its candidate_directory from the score report",
    )
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--title", default="Kleinwagen picker angle candidates")
    parser.add_argument(
        "--subtitle",
        default="Original frames from one isolated run; viewer angles ranked by normalized silhouette IoU",
    )
    args = parser.parse_args()
    print(compose(args))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
