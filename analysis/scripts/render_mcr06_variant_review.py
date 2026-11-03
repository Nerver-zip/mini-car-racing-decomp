#!/usr/bin/env python3
"""Render isolated picker captures beside all 13 local DAT variants."""

from __future__ import annotations

import argparse
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFont


PICKER_CROP = (416, 242, 584, 326)
CELL_SIZE = (300, 150)
CELL_WIDTH = 350
CELL_HEIGHT = 205
BACKGROUND = (17, 24, 39)
BORDER = (71, 85, 105)
TEXT = (241, 245, 249)
MUTED = (189, 199, 214)


def load_font(size: int, *, bold: bool = False) -> ImageFont.FreeTypeFont | ImageFont.ImageFont:
    candidates = (
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
        if bold else "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/noto/NotoSans-Bold.ttf"
        if bold else "/usr/share/fonts/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf"
        if bold else "/usr/share/fonts/TTF/DejaVuSans.ttf",
    )
    for candidate in candidates:
        if Path(candidate).is_file():
            return ImageFont.truetype(candidate, size)
    return ImageFont.load_default()


def fit_black(image: Image.Image, size: tuple[int, int]) -> Image.Image:
    canvas = Image.new("RGB", size, (0, 0, 0))
    scale = min(size[0] / image.width, size[1] / image.height)
    fitted = image.resize(
        (max(1, round(image.width * scale)), max(1, round(image.height * scale))),
        Image.Resampling.LANCZOS,
    )
    canvas.paste(fitted, ((size[0] - fitted.width) // 2, (size[1] - fitted.height) // 2))
    return canvas


def load_picker_crop(path: Path) -> Image.Image:
    with Image.open(path) as source:
        image = source.convert("RGB")
    if image.width < 640 or image.height < 480:
        raise ValueError(f"picker capture is smaller than 640x480: {path}")
    return fit_black(image.crop(PICKER_CROP), CELL_SIZE)


def load_viewer_vehicle(path: Path) -> Image.Image:
    with Image.open(path) as source:
        image = source.convert("RGB")
    if image.width < 600 or image.height < 600:
        raise ValueError(f"viewer capture is smaller than the 600x600 vehicle viewport: {path}")
    viewport = image.crop((0, 0, 600, 600))
    background = Image.new("RGB", viewport.size, viewport.getpixel((0, 0)))
    difference = ImageChops.difference(viewport, background).convert("L")
    mask = difference.point(lambda value: 255 if value > 20 else 0)
    bounds = mask.getbbox()
    if bounds is None:
        raise ValueError(f"viewer capture contains no visible vehicle: {path}")
    isolated = Image.new("RGB", viewport.size, (0, 0, 0))
    isolated.paste(viewport, mask=mask)
    fitted = fit_black(isolated.crop(bounds), (220, 120))
    panel = Image.new("RGB", CELL_SIZE, (0, 0, 0))
    panel.paste(fitted, ((CELL_SIZE[0] - fitted.width) // 2,
                         (CELL_SIZE[1] - fitted.height) // 2))
    return panel


def render_comparison(
    *,
    label: str,
    capture_path: Path,
    viewer_dir: Path,
    model: int,
    first_dat_id: int,
) -> Image.Image:
    cells = [("Original picker thumbnail", load_picker_crop(capture_path))]
    for variant in range(13):
        dat_id = first_dat_id + variant
        capture = viewer_dir / f"model-{model}-variant-{variant}-dat-{dat_id}.ppm"
        if not capture.is_file():
            raise FileNotFoundError(f"missing viewer capture: {capture}")
        cells.append((f"Viewer variant {variant} | DAT {dat_id}", load_viewer_vehicle(capture)))

    columns = 4
    rows = (len(cells) + columns - 1) // columns
    content_top = 78
    footer_height = 44
    canvas_size = (columns * CELL_WIDTH, content_top + rows * CELL_HEIGHT + footer_height)
    sheet = Image.new("RGB", canvas_size, BACKGROUND)
    draw = ImageDraw.Draw(sheet)
    title_font = load_font(25, bold=True)
    label_font = load_font(17, bold=True)
    footer_font = load_font(15)
    draw.text((24, 16), f"{label} | model row {model}: original vs all DAT variants",
              fill=TEXT, font=title_font)

    for index, (item_label, panel) in enumerate(cells):
        x = (index % columns) * CELL_WIDTH + 24
        y = content_top + (index // columns) * CELL_HEIGHT
        draw.text((x, y), item_label, fill=TEXT, font=label_font)
        sheet.paste(panel, (x, y + 29))
        draw.rectangle((x, y + 29, x + CELL_SIZE[0] - 1, y + 29 + CELL_SIZE[1] - 1),
                       outline=BORDER, width=2)

    draw.text(
        (24, canvas_size[1] - 28),
        "Framing normalized for inspection; camera, scale, lighting, and raster are unmatched. Variant choice is qualitative.",
        fill=MUTED,
        font=footer_font,
    )
    return sheet


def render(args: argparse.Namespace) -> Path:
    comparisons: list[tuple[str, int, int, Path]] = []
    if args.capture is not None:
        comparisons.append((args.label, args.model, args.first_dat_id, args.capture))
    for label, model, first_dat_id, capture in args.comparison or ():
        comparisons.append((label, int(model), int(first_dat_id), Path(capture)))

    sheets = [
        render_comparison(
            label=label,
            capture_path=capture,
            viewer_dir=args.viewer_dir,
            model=model,
            first_dat_id=first_dat_id,
        )
        for label, model, first_dat_id, capture in comparisons
    ]
    if len(sheets) == 1:
        sheet = sheets[0]
    else:
        columns = 2
        rows = (len(sheets) + columns - 1) // columns
        sheet_width = sheets[0].width
        sheet_height = sheets[0].height
        sheet = Image.new("RGB", (columns * sheet_width, rows * sheet_height), BACKGROUND)
        for index, comparison in enumerate(sheets):
            sheet.paste(
                comparison,
                ((index % columns) * sheet_width, (index // columns) * sheet_height),
            )
    args.output.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(args.output, format="PNG", optimize=True)
    return args.output


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--capture", type=Path)
    parser.add_argument("--viewer-dir", type=Path, required=True)
    parser.add_argument("--model", type=int)
    parser.add_argument("--first-dat-id", type=int)
    parser.add_argument("--label")
    parser.add_argument(
        "--comparison",
        action="append",
        nargs=4,
        metavar=("LABEL", "MODEL", "FIRST_DAT_ID", "CAPTURE"),
        help="add another picker capture and its all-variant comparison; repeat as needed",
    )
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    single_fields = (args.capture, args.model, args.first_dat_id, args.label)
    if args.capture is not None and any(value is None for value in single_fields):
        parser.error("--capture requires --model, --first-dat-id, and --label")
    if args.capture is None and any(value is not None for value in single_fields[1:]):
        parser.error("--model, --first-dat-id, and --label require --capture")
    if args.capture is not None and not args.capture.is_file():
        parser.error(f"picker capture does not exist: {args.capture}")
    if not args.comparison and args.capture is None:
        parser.error("provide --capture details or at least one --comparison")
    for label, model, first_dat_id, capture in args.comparison or ():
        if not label:
            parser.error("comparison label must not be empty")
        try:
            parsed_model = int(model)
            parsed_first_dat_id = int(first_dat_id)
        except ValueError:
            parser.error("comparison model and first DAT ID must be integers")
        if parsed_model < 0 or parsed_first_dat_id < 0:
            parser.error("comparison model and first DAT ID must be nonnegative")
        if not Path(capture).is_file():
            parser.error(f"picker capture does not exist: {capture}")
    if args.capture is not None and (args.model < 0 or args.first_dat_id < 0):
        parser.error("model and first DAT ID must be nonnegative")
    if not args.viewer_dir.is_dir():
        parser.error(f"viewer capture directory does not exist: {args.viewer_dir}")
    return args


if __name__ == "__main__":
    print(render(parse_args()))
