#!/usr/bin/env python3
"""Draw the launcher's icon: an original toy car on a road, from above.

Writes mini-car-racing.png (256 pixels) and mini-car-racing.ico beside this
script. Both are committed, so builds do not need Pillow.
"""

from pathlib import Path

from PIL import Image, ImageDraw

SIZE = 1024  # drawn large, then reduced


def quad(draw, front, back, half, offset, color):
    """A rectangle in the car's own frame; the car points up and right."""
    from math import cos, radians, sin

    angle = radians(-52)
    fx, fy = cos(angle), sin(angle)
    sx, sy = -fy, fx
    length = SIZE * 0.80

    def at(along, across):
        return (SIZE / 2 + (fx * along + sx * across) * length,
                SIZE / 2 + (fy * along + sy * across) * length)

    draw.polygon([at(front, offset - half), at(front, offset + half), at(back, offset + half),
                  at(back, offset - half)], fill=color)


def main():
    ground, road, paint = (217, 106, 31), (42, 45, 51), (244, 241, 232)
    red, yellow, dark = (201, 42, 34), (255, 198, 10), (20, 21, 24)
    picture = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    scene = Image.new("RGBA", (SIZE, SIZE), ground)
    draw = ImageDraw.Draw(scene)
    quad(draw, 1, -1, 0.44, 0, red)
    for i in range(-10, 10, 2):
        quad(draw, (i + 1) / 10, i / 10, 0.44, 0, paint)
    quad(draw, 1, -1, 0.38, 0, road)
    for offset in (-0.27, 0.27):
        quad(draw, 0.36, 0.18, 0.07, offset, dark)
        quad(draw, -0.18, -0.38, 0.07, offset, dark)
    quad(draw, 0.46, -0.46, 0.23, 0, yellow)
    quad(draw, 0.46, -0.46, 0.05, 0, dark)
    quad(draw, 0.19, 0.04, 0.18, 0, dark)
    quad(draw, -0.22, -0.32, 0.17, 0, dark)
    quad(draw, -0.40, -0.49, 0.29, 0, red)
    mask = Image.new("L", (SIZE, SIZE), 0)
    ImageDraw.Draw(mask).rounded_rectangle((20, 20, SIZE - 20, SIZE - 20), 190, fill=255)
    picture.paste(scene, (0, 0), mask)
    here = Path(__file__).resolve().parent
    icon = picture.resize((256, 256), Image.Resampling.LANCZOS)
    icon.save(here / "mini-car-racing.png", optimize=True)
    icon.save(here / "mini-car-racing.ico", sizes=[(n, n) for n in (16, 24, 32, 48, 64, 128, 256)])


main()
