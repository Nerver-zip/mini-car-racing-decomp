#!/usr/bin/env python3
"""Compare the reconstructed picker transform with four isolated picker crops."""

from __future__ import annotations

import argparse
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

from render_mcr06_pr_evidence import open_viewer_vehicle


MODELS = (
    ("Micro", 0, 274, (76, 248)),
    ("Kleinwagen", 1, 287, (1164, 248)),
    ("Meloreas", 6, 326, (76, 840)),
    ("Hengst", 7, 339, (1164, 840)),
)
BACKGROUND = (17, 24, 39)
CARD = (31, 41, 55)
BORDER = (71, 85, 105)
TEXT = (241, 245, 249)
MUTED = (189, 199, 214)
WARNING = (251, 191, 36)
PANEL_SIZE = (470, 230)


def font(size: int, bold: bool = False) -> ImageFont.FreeTypeFont | ImageFont.ImageFont:
    path = Path(
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
        if bold else "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
    )
    return ImageFont.truetype(path, size) if path.is_file() else ImageFont.load_default()


def render(source_sheet: Path, capture_dir: Path, output: Path) -> Path:
    with Image.open(source_sheet) as source:
        review = source.convert("RGB")
    if review.size != (2240, 1360):
        raise ValueError(f"unexpected original review sheet size: {review.size}")

    card_width = 1020
    card_height = 350
    margin = 36
    gap = 24
    header = 126
    footer = 88
    canvas = Image.new(
        "RGB", (margin * 2 + card_width * 2 + gap,
                header + margin + card_height * 2 + gap + footer), BACKGROUND
    )
    draw = ImageDraw.Draw(canvas)
    draw.text((margin, 22), "Picker transform review | four representative vehicles",
              fill=TEXT, font=font(30, True))
    draw.text((margin, 68),
              "Original crops vs DAT variant 8 under the traced angle-90 body transform",
              fill=MUTED, font=font(18))

    for index, (name, model, dat_id, (source_x, source_y)) in enumerate(MODELS):
        x = margin + (index % 2) * (card_width + gap)
        y = header + margin + (index // 2) * (card_height + gap)
        draw.rounded_rectangle((x, y, x + card_width, y + card_height), radius=12,
                               fill=CARD, outline=BORDER, width=2)
        draw.text((x + 20, y + 14), name, fill=TEXT, font=font(22, True))
        draw.text((x + 20, y + 44),
                  f"Model {model} | variant 8 / DAT {dat_id} candidate",
                  fill=MUTED, font=font(15))

        original = review.crop((source_x + 1, source_y + 1,
                                source_x + PANEL_SIZE[0] - 1,
                                source_y + PANEL_SIZE[1] - 1))
        capture = capture_dir / f"model-{model}-variant-8-dat-{dat_id}.ppm"
        reconstructed = open_viewer_vehicle(capture).resize(
            PANEL_SIZE, Image.Resampling.LANCZOS
        )
        lefts = (x + 28, x + 522)
        top = y + 78
        for panel_x, panel, label in zip(
            lefts, (original, reconstructed),
            ("Isolated original picker crop", "Viewer | integer scanline + body transform"),
            strict=True,
        ):
            canvas.paste(panel, (panel_x, top))
            draw.rectangle((panel_x, top, panel_x + PANEL_SIZE[0] - 1,
                            top + PANEL_SIZE[1] - 1), outline=BORDER, width=2)
            draw.text((panel_x, top + PANEL_SIZE[1] + 8), label,
                      fill=MUTED, font=font(14))

    draw.text((margin, canvas.height - 58),
              "Variant 8 is a visual candidate. Native projection, row-run masks, lighting, and runtime variant are unmatched.",
              fill=WARNING, font=font(15))
    draw.text((margin, canvas.height - 32),
              "This review does not change the 104-resource reference status: NOT_COMPARED.",
              fill=MUTED, font=font(14))
    output.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(output, format="PNG", optimize=True)
    return output


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-sheet", type=Path, required=True)
    parser.add_argument("--capture-dir", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    render(args.source_sheet, args.capture_dir, args.output)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
