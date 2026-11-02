#!/usr/bin/env python3
"""Render a contact sheet from the local 104-resource MCR-06 batch."""

from __future__ import annotations

import argparse
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFont


FIRST_DAT_ID = (266, 279, 253, 292, 305, 344, 318, 331)
MODEL_LABELS = (
    "Micro", "Kleinwagen", "Straßenkreuzer", "Kleinlaster",
    "Transporter", "Multi", "Meloreas", "Hengst",
)
CELL_SIZE = (160, 136)
PREVIEW_SIZE = (132, 96)
BACKGROUND = (17, 24, 39)
CARD = (31, 41, 55)
BORDER = (71, 85, 105)
TEXT = (241, 245, 249)
MUTED = (189, 199, 214)


def load_font(size: int, *, bold: bool = False) -> ImageFont.FreeTypeFont | ImageFont.ImageFont:
    candidate = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf" if bold else \
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
    if Path(candidate).is_file():
        return ImageFont.truetype(candidate, size)
    return ImageFont.load_default()


def preview_vehicle(path: Path) -> Image.Image:
    with Image.open(path) as source:
        image = source.convert("RGB").crop((0, 0, 600, 600))
    background = Image.new("RGB", image.size, image.getpixel((0, 0)))
    difference = ImageChops.difference(image, background).convert("L")
    bounds = difference.point(lambda value: 255 if value > 18 else 0).getbbox()
    if bounds is None:
        raise ValueError(f"capture contains no visible vehicle: {path}")
    car = image.crop(bounds)
    scale = min(PREVIEW_SIZE[0] / car.width, PREVIEW_SIZE[1] / car.height)
    resized = car.resize(
        (max(1, round(car.width * scale)), max(1, round(car.height * scale))),
        Image.Resampling.LANCZOS,
    )
    panel = Image.new("RGB", PREVIEW_SIZE, (64, 74, 87))
    panel.paste(resized, ((PREVIEW_SIZE[0] - resized.width) // 2,
                          (PREVIEW_SIZE[1] - resized.height) // 2))
    return panel


def render(capture_dir: Path, output: Path) -> Path:
    columns = 13
    title_height = 84
    footer_height = 42
    width = columns * CELL_SIZE[0]
    height = title_height + 8 * CELL_SIZE[1] + footer_height
    sheet = Image.new("RGB", (width, height), BACKGROUND)
    draw = ImageDraw.Draw(sheet)
    draw.text((18, 12), "Asphalt Duell vehicle previews | 104 canonical resources",
              fill=TEXT, font=load_font(27, bold=True))
    draw.text((20, 49),
              "Mode-1 generated wheels | embedded cap applied; steering/spin transforms traced, live angles unobserved",
              fill=MUTED, font=load_font(15))

    for model, first_id in enumerate(FIRST_DAT_ID):
        for variant in range(columns):
            dat_id = first_id + variant
            capture = capture_dir / f"model-{model}-variant-{variant}-dat-{dat_id}.ppm"
            if not capture.is_file():
                raise FileNotFoundError(f"missing capture: {capture}")
            x = variant * CELL_SIZE[0]
            y = title_height + model * CELL_SIZE[1]
            draw.rounded_rectangle(
                (x + 4, y + 3, x + CELL_SIZE[0] - 4, y + CELL_SIZE[1] - 3),
                radius=5, fill=CARD, outline=BORDER, width=1,
            )
            label = f"M{model} V{variant} | DAT {dat_id}"
            draw.text((x + 12, y + 7), label, fill=TEXT, font=load_font(12, bold=True))
            image = preview_vehicle(capture)
            sheet.paste(image, (x + (CELL_SIZE[0] - PREVIEW_SIZE[0]) // 2, y + 27))
            draw.text((x + 11, y + 126), MODEL_LABELS[model], fill=MUTED,
                      font=load_font(10))

    draw.text((18, height - 26),
              "Integer preview; native projection, row-run masks, lighting, runtime variant, and live wheel angles remain unmatched.",
              fill=MUTED, font=load_font(13))
    output.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(output, format="PNG", optimize=True)
    return output


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--capture-dir", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    render(args.capture_dir, args.output)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
