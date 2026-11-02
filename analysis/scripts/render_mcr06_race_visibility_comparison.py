#!/usr/bin/env python3
"""Build a labeled context sheet from two or three ignored race captures."""

from __future__ import annotations

import argparse
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


REPO = Path(__file__).resolve().parents[2]
FONT_PATH = Path("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf")


def load_font(size: int) -> ImageFont.ImageFont:
    if FONT_PATH.is_file():
        return ImageFont.truetype(str(FONT_PATH), size)
    return ImageFont.load_default()


def game_window(path: Path) -> Image.Image:
    with Image.open(path) as source:
        image = source.convert("RGB")
        if image.width < 640 or image.height < 480:
            raise ValueError(f"capture is smaller than 640x480: {path}")
        return image.crop((0, 0, 640, 480))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--initial-image", required=True, type=Path)
    parser.add_argument("--desert-image", required=True, type=Path)
    parser.add_argument("--second-next-image", type=Path)
    parser.add_argument(
        "--output",
        type=Path,
        default=REPO / "analysis/raw/mcr06-race-course-visibility-context-20261102.png",
    )
    args = parser.parse_args()

    captures = [
        ("INITIAL / DAT 0", "race clock 8.00s", game_window(args.initial_image)),
        ("DESERT / DAT 1", "race clock 7.67s", game_window(args.desert_image)),
    ]
    if args.second_next_image:
        captures.append(
            (
                "TWO ARROWS / DAT 2",
                "race clock 9.52s",
                game_window(args.second_next_image),
            )
        )

    header_height = 88
    label_height = 34
    panel_height = label_height + 480
    if len(captures) == 2:
        canvas = Image.new("RGB", (1280, header_height + panel_height), "#151923")
        positions = [(0, header_height), (640, header_height)]
    else:
        gap = 18
        canvas = Image.new(
            "RGB", (1280, header_height + panel_height * 2 + gap), "#151923"
        )
        positions = [
            (0, header_height),
            (640, header_height),
            (320, header_height + panel_height + gap),
        ]

    draw = ImageDraw.Draw(canvas)
    draw.text((20, 10), "Asphalt Duell race-start context", fill="white", font=load_font(24))
    draw.text(
        (20, 48),
        "Separate isolated captures; memory samples followed screenshot stabilization and are not frame-locked.",
        fill="#cbd5e1",
        font=load_font(13),
    )
    for (title, clock, capture), (x, y) in zip(captures, positions):
        draw.rectangle((x, y, x + 639, y + label_height - 1), fill="#263246")
        draw.text((x + 16, y + 2), title, fill="white", font=load_font(14))
        draw.text((x + 16, y + 18), clock, fill="#cbd5e1", font=load_font(11))
        canvas.paste(capture, (x, y + label_height))
    draw.line((640, header_height, 640, header_height + panel_height), fill="#94a3b8", width=2)
    if len(captures) == 3:
        draw.line(
            (0, header_height + panel_height + 9, 1279, header_height + panel_height + 9),
            fill="#475569",
            width=2,
        )

    args.output.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(args.output, format="PNG", optimize=True)
    print(f"output={args.output}")
    print(f"dimensions={canvas.width}x{canvas.height}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
