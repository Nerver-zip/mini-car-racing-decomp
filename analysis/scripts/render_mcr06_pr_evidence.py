#!/usr/bin/env python3
"""Compose a qualitative MCR-06 picker-to-viewer comparison sheet."""

from __future__ import annotations

import argparse
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


MODELS = (
    ("Micro", "Model 0 / Variant 0 / DAT 266", 0, 0, 266, "catalog mapping"),
    ("Kleinwagen", "Model 1 / Variant 0 / DAT 279", 1, 0, 279, "catalog mapping"),
    ("Meloreas", "Model 6 / Variant 8 / DAT 326", 6, 8, 326, "row mapping inferred"),
    ("Hengst", "Model 7 / Variant 8 / DAT 339", 7, 8, 339, "row mapping inferred"),
)

CANVAS = (2240, 1530)
CARD_WIDTH = 1056
CARD_HEIGHT = 640
IMAGE_SIZE = (470, 352)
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


def open_picker_capture(path: Path) -> Image.Image:
    with Image.open(path) as image:
        image = image.convert("RGB")
        if image.width < 640 or image.height < 480:
            raise ValueError(f"picker capture is smaller than 640x480: {path}")
        # The isolated runner places the verified 640x480 Wine desktop at the
        # top-left of its private 1024x768 Xvfb screen.
        return image.crop((0, 0, 640, 480))


def open_viewer_capture(path: Path) -> Image.Image:
    with Image.open(path) as image:
        image = image.convert("RGB")
        if image.width < 600 or image.height < 600:
            raise ValueError(f"viewer capture is smaller than the 600x600 vehicle viewport: {path}")
        viewport = image.crop((0, 0, 600, 600)).resize((IMAGE_SIZE[1], IMAGE_SIZE[1]), Image.Resampling.LANCZOS)
        panel = Image.new("RGB", IMAGE_SIZE, (64, 73, 86))
        panel.paste(viewport, ((IMAGE_SIZE[0] - viewport.width) // 2, 0))
        return panel


def fit(image: Image.Image) -> Image.Image:
    return image.resize(IMAGE_SIZE, Image.Resampling.LANCZOS)


def compose(args: argparse.Namespace) -> Path:
    captures = {
        "Micro": args.micro_capture,
        "Kleinwagen": args.kleinwagen_capture,
        "Meloreas": args.meloreas_capture,
        "Hengst": args.hengst_capture,
    }
    sheet = Image.new("RGB", CANVAS, BACKGROUND)
    draw = ImageDraw.Draw(sheet)
    title_font = load_font(42, bold=True)
    subtitle_font = load_font(22)
    card_title_font = load_font(28, bold=True)
    label_font = load_font(17, bold=True)
    note_font = load_font(17)

    draw.text((48, 34), "Isolated picker review | textured vehicle previews", fill=TEXT, font=title_font)
    draw.text(
        (50, 91),
        "Fresh pinned-build Micro capture plus representative variants | qualitative comparison only",
        fill=MUTED,
        font=subtitle_font,
    )

    for index, (name, mapping, model, variant, dat_id, mapping_status) in enumerate(MODELS):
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

        source = fit(open_picker_capture(captures[name]))
        preview_path = args.viewer_dir / f"model-{model}-variant-{variant}-dat-{dat_id}.ppm"
        preview = open_viewer_capture(preview_path)
        image_top = top + 103
        original_left = left + 28
        preview_left = left + 528
        for x, image in ((original_left, source), (preview_left, preview)):
            sheet.paste(image, (x, image_top))
            draw.rectangle(
                (x, image_top, x + IMAGE_SIZE[0] - 1, image_top + IMAGE_SIZE[1] - 1),
                outline=BORDER,
                width=2,
            )
        draw.text((original_left + 2, image_top + 358), "Original isolated picker", fill=MUTED, font=label_font)
        draw.text((preview_left + 2, image_top + 358), "Viewer preview | candidate wheels inferred", fill=MUTED, font=label_font)
        draw.text(
            (left + 28, top + 540),
            "Body, camera, and scale differ; this does not establish pixel parity.",
            fill=WARNING,
            font=note_font,
        )

    draw.text(
        (50, 1492),
        "The viewer-only wheel geometry remains inferred. Matrix reference status stays NOT_COMPARED for all 104 resources.",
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
    if not args.viewer_dir.is_dir():
        parser.error(f"viewer capture directory does not exist: {args.viewer_dir}")
    return args


if __name__ == "__main__":
    output = compose(parse_args())
    print(output)
