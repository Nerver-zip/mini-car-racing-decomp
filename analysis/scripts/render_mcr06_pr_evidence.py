#!/usr/bin/env python3
"""Compose a qualitative MCR-06 picker-to-viewer comparison sheet."""

from __future__ import annotations

import argparse
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFont


MODELS = (
    (
        "Micro", "Model 0 / Variant 0 DAT 266 / Variant 8 DAT 274", 0, 266, 274,
        "row derived; variant 8 is a visual candidate",
    ),
    (
        "Kleinwagen", "Model 1 / Variant 0 DAT 279 / Variant 8 DAT 287", 1, 279, 287,
        "row derived; variant 8 is a visual candidate",
    ),
    (
        "Meloreas", "Model 6 / Variant 0 DAT 318 / Variant 8 DAT 326", 6, 318, 326,
        "row derived; variant 8 is a visual candidate",
    ),
    (
        "Hengst", "Model 7 / Variant 0 DAT 331 / Variant 8 DAT 339", 7, 331, 339,
        "row derived; variant 8 is a visual candidate",
    ),
)

OPTIONAL_MODELS = (
    (
        "Straßenkreuzer", "Model 2 / Variant 0 DAT 253 / Variant 8 DAT 261", 2, 253, 261,
        "row derived from two right-arrow events; variant 8 is a visual candidate",
    ),
    (
        "Kleinlaster", "Model 3 / Variant 0 DAT 292 / Variant 8 DAT 300", 3, 292, 300,
        "row derived from three right-arrow events; variant 8 is a visual candidate",
    ),
    (
        "Transporter", "Model 4 / Variant 0 DAT 305 / Variant 8 DAT 313", 4, 305, 313,
        "row derived from four right-arrow events; variant 8 is a visual candidate",
    ),
    (
        "Multi", "Model 5 / Variant 0 DAT 344 / Variant 8 DAT 352", 5, 344, 352,
        "row derived from five right-arrow events; variant 8 is a visual candidate",
    ),
)
CANVAS_WIDTH = 2240
CARD_WIDTH = 1056
CARD_HEIGHT = 560
IMAGE_SIZE = (300, 150)
PICKER_CROP = (416, 242, 584, 326)
BACKGROUND = (17, 24, 39)
CARD = (31, 41, 55)
BORDER = (71, 85, 105)
TEXT = (241, 245, 249)
MUTED = (189, 199, 214)
WARNING = (251, 191, 36)


def load_font(size: int, bold: bool = False) -> ImageFont.FreeTypeFont | ImageFont.ImageFont:
    candidates = (
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
        if bold
        else "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf"
        if bold
        else "/usr/share/fonts/TTF/DejaVuSans.ttf",
    )
    for candidate in candidates:
        if Path(candidate).is_file():
            return ImageFont.truetype(candidate, size)
    return ImageFont.load_default()


def open_picker_vehicle(path: Path) -> Image.Image:
    with Image.open(path) as image:
        image = image.convert("RGB")
        if image.width < 640 or image.height < 480:
            raise ValueError(f"picker capture is smaller than 640x480: {path}")
        # The isolated runner places the verified 640x480 Wine desktop at the
        # top-left of its private 1024x768 Xvfb screen. Keep the actual car
        # preview and its black background, excluding menu controls and scene.
        return image.crop(PICKER_CROP)


def fit_black(image: Image.Image, size: tuple[int, int]) -> Image.Image:
    canvas = Image.new("RGB", size, (0, 0, 0))
    scale = min(size[0] / image.width, size[1] / image.height)
    fitted = image.resize(
        (max(1, round(image.width * scale)), max(1, round(image.height * scale))),
        Image.Resampling.LANCZOS,
    )
    canvas.paste(fitted, ((size[0] - fitted.width) // 2, (size[1] - fitted.height) // 2))
    return canvas


def open_viewer_vehicle(path: Path) -> Image.Image:
    with Image.open(path) as image:
        image = image.convert("RGB")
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
        vehicle = isolated.crop(bounds)
        # The original UI leaves substantial black margin around its thumbnail.
        # Normalize only the framing to that window; this is not a camera or
        # pixel-scale match.
        fitted = fit_black(vehicle, (220, 120))
        panel = Image.new("RGB", IMAGE_SIZE, (0, 0, 0))
        panel.paste(fitted, ((IMAGE_SIZE[0] - fitted.width) // 2,
                             (IMAGE_SIZE[1] - fitted.height) // 2))
        return panel


def compose(args: argparse.Namespace) -> Path:
    captures = {
        "Micro": args.micro_capture,
        "Kleinwagen": args.kleinwagen_capture,
        "Meloreas": args.meloreas_capture,
        "Hengst": args.hengst_capture,
    }
    additional_models = []
    optional_captures = (
        args.model_2_capture,
        args.model_3_capture,
        args.model_4_capture,
        args.model_5_capture,
    )
    for spec, capture in zip(OPTIONAL_MODELS, optional_captures, strict=True):
        if capture is not None:
            captures[spec[0]] = capture
            additional_models.append(spec)
    models = tuple(sorted((*MODELS, *additional_models), key=lambda item: item[2]))
    rows = (len(models) + 1) // 2
    canvas_height = max(1360, 145 + rows * CARD_HEIGHT + (rows - 1) * 32 + 60)
    sheet = Image.new("RGB", (CANVAS_WIDTH, canvas_height), BACKGROUND)
    draw = ImageDraw.Draw(sheet)
    title_font = load_font(42, bold=True)
    subtitle_font = load_font(22)
    card_title_font = load_font(28, bold=True)
    label_font = load_font(17, bold=True)
    note_font = load_font(17)

    draw.text(
        (48, 34), "Picker thumbnails vs DAT variants 0 and 8",
        fill=TEXT, font=title_font,
    )
    draw.text(
        (50, 91),
        "Isolated pinned-build captures | compare each traced row with two DAT variants",
        fill=MUTED,
        font=subtitle_font,
    )

    for index, (name, mapping, model, variant0_dat, variant8_dat, mapping_status) in enumerate(models):
        column = index % 2
        row = index // 2
        left = 48 + column * (CARD_WIDTH + 32)
        top = 145 + row * (CARD_HEIGHT + 32)
        draw.rounded_rectangle(
            (left, top, left + CARD_WIDTH, top + CARD_HEIGHT),
            radius=14,
            fill=CARD,
            outline=BORDER,
            width=2,
        )
        draw.text((left + 24, top + 18), name, fill=TEXT, font=card_title_font)
        draw.text(
            (left + 26, top + 56),
            f"{mapping} | {mapping_status}",
            fill=MUTED,
            font=subtitle_font,
        )

        source = fit_black(open_picker_vehicle(captures[name]), IMAGE_SIZE)
        variant0_path = args.viewer_dir / f"model-{model}-variant-0-dat-{variant0_dat}.ppm"
        variant8_path = args.viewer_dir / f"model-{model}-variant-8-dat-{variant8_dat}.ppm"
        variant0 = open_viewer_vehicle(variant0_path)
        variant8 = open_viewer_vehicle(variant8_path)
        image_top = top + 103
        panel_lefts = (left + 28, left + 378, left + 728)
        for x, image in zip(panel_lefts, (source, variant0, variant8), strict=True):
            sheet.paste(image, (x, image_top))
            draw.rectangle(
                (x, image_top, x + IMAGE_SIZE[0] - 1, image_top + IMAGE_SIZE[1] - 1),
                outline=BORDER,
                width=2,
            )
        labels = (
            "Native picker thumbnail",
            f"Variant 0 | DAT {variant0_dat}",
            f"Variant 8 | DAT {variant8_dat}",
        )
        for x, label in zip(panel_lefts, labels, strict=True):
            draw.text((x + 2, image_top + 156), label, fill=MUTED, font=label_font)
        draw.text(
            (left + 28, top + 540),
            "Variant 8 is a visual candidate; capture value unread. Camera/raster unmatched.",
            fill=WARNING,
            font=note_font,
        )

    draw.text(
        (50, canvas_height - 33),
        "Static fallback: active profile rows use variant 8 when the copied config byte is -1. Live pointer/value remain unverified; all 104 NOT_COMPARED.",
        fill=MUTED,
        font=note_font,
    )
    args.output.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(args.output, format="PNG", optimize=True)
    return args.output


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--micro-capture", type=Path, required=True)
    parser.add_argument("--kleinwagen-capture", type=Path, required=True)
    parser.add_argument("--meloreas-capture", type=Path, required=True)
    parser.add_argument("--hengst-capture", type=Path, required=True)
    parser.add_argument("--model-2-capture", type=Path)
    parser.add_argument("--model-3-capture", type=Path)
    parser.add_argument("--model-4-capture", type=Path)
    parser.add_argument("--model-5-capture", type=Path)
    parser.add_argument("--viewer-dir", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    for path in (
        args.micro_capture,
        args.kleinwagen_capture,
        args.meloreas_capture,
        args.hengst_capture,
    ):
        if not path.is_file():
            parser.error(f"picker capture does not exist: {path}")
    optional_captures = (
        args.model_2_capture,
        args.model_3_capture,
        args.model_4_capture,
        args.model_5_capture,
    )
    for model, path in zip((2, 3, 4, 5), optional_captures, strict=True):
        if path is not None and not path.is_file():
            parser.error(f"model-{model} picker capture does not exist: {path}")
    if not args.viewer_dir.is_dir():
        parser.error(f"viewer capture directory does not exist: {args.viewer_dir}")
    return args


if __name__ == "__main__":
    output = compose(parse_args())
    print(output)
