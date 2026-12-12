#!/usr/bin/env python3
"""Side-by-side sheets for the rear-object sprite verifier (MCR-13 pass V6).

Reads the rasters written by `mcr_fun_rear_sprite_verify --out DIR` (RGB565, 640x220) and
writes one PNG per item. Each row is one captured draw, cropped to the sprite rectangle with a
2-pixel margin and enlarged 4x. Columns: original before the blit, original after the blit,
native composite (over the same original background), and a difference panel where pixels that
differ from the original are red.

Usage:
  fun_rear_sprite_sheet.py RASTER_DIR OUT_PNG [--title TEXT]

Outputs contain only ignored local Original pixels; write them under analysis/raw/.
"""

from __future__ import annotations

import argparse
import re
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

WIDTH, HEIGHT = 640, 220
SCALE = 4
MARGIN = 2


def load_rgb565(path: Path) -> np.ndarray:
    raw = np.fromfile(path, dtype="<u2")
    if raw.size != WIDTH * HEIGHT:
        raise ValueError(f"unexpected raster size in {path.name}")
    raw = raw.reshape(HEIGHT, WIDTH).astype(np.uint32)
    r5 = (raw >> 11) & 31
    g6 = (raw >> 5) & 63
    b5 = raw & 31
    out = np.stack([(r5 << 3) | (r5 >> 2), (g6 << 2) | (g6 >> 4), (b5 << 3) | (b5 >> 2)], axis=-1)
    return out.astype(np.uint8)


def read_meta(path: Path) -> dict[str, int | str]:
    meta: dict[str, int | str] = {}
    for line in path.read_text().splitlines():
        key, _, value = line.partition(" ")
        meta[key] = value if key == "name" else int(value)
    return meta


def crop(image: np.ndarray, left: int, top: int, width: int, height: int) -> np.ndarray:
    x0, y0 = max(0, left - MARGIN), max(0, top - MARGIN)
    x1, y1 = min(WIDTH, left + width + MARGIN), min(HEIGHT, top + height + MARGIN)
    part = image[y0:y1, x0:x1]
    return np.kron(part, np.ones((SCALE, SCALE, 1), dtype=np.uint8))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("raster_dir", type=Path)
    parser.add_argument("out_png", type=Path)
    parser.add_argument("--title", default="")
    args = parser.parse_args()

    metas = sorted(args.raster_dir.glob("rec*.txt"), key=lambda p: int(re.match(r"rec(\d+)", p.name).group(1)))
    if not metas:
        raise SystemExit(f"no rec*.txt metadata in {args.raster_dir}")
    rows = []
    for meta_path in metas:
        meta = read_meta(meta_path)
        stem = meta_path.with_suffix("")
        pre = load_rgb565(stem.with_name(stem.name + "_pre.rgb565"))
        orig = load_rgb565(stem.with_name(stem.name + "_orig.rgb565"))
        native = load_rgb565(stem.with_name(stem.name + "_native.rgb565"))
        args_rect = (int(meta["left"]), int(meta["top"]), int(meta["width"]), int(meta["height"]))
        diff = orig.copy()
        differs = np.any(orig != native, axis=-1)
        diff[differs] = (255, 0, 0)
        panels = [crop(pre, *args_rect), crop(orig, *args_rect), crop(native, *args_rect), crop(diff, *args_rect)]
        rows.append((meta, panels, int(differs[args_rect[1]:args_rect[1] + args_rect[3],
                                              args_rect[0]:args_rect[0] + args_rect[2]].sum())))

    label_h, gap, header_h = 22, 10, 22
    cell_w = max(p.shape[1] for _, panels, _ in rows for p in panels)
    cell_h = max(p.shape[0] for _, panels, _ in rows for p in panels)
    title_h = 28 if args.title else 0
    width = 4 * cell_w + 5 * gap
    height = title_h + header_h + len(rows) * (cell_h + label_h + gap) + gap
    sheet = Image.new("RGB", (width, height), (24, 24, 24))
    draw = ImageDraw.Draw(sheet)
    if args.title:
        draw.text((gap, 8), args.title, fill=(230, 230, 230))
    headers = ["original before", "original after", "native composite", "difference (red = native differs)"]
    for col, text in enumerate(headers):
        draw.text((gap + col * (cell_w + gap), title_h + 4), text, fill=(200, 200, 200))
    for row_index, (meta, panels, in_rect) in enumerate(rows):
        y = title_h + header_h + row_index * (cell_h + label_h + gap)
        draw.text((gap, y + 4), f"tick {meta['tick']}  frame {meta['frame']}  origin ({meta['left']},{meta['top']})  "
                  f"size {meta['width']}x{meta['height']}  native mismatch px {in_rect}", fill=(230, 230, 230))
        for col, panel in enumerate(panels):
            sheet.paste(Image.fromarray(panel), (gap + col * (cell_w + gap), y + label_h))
    args.out_png.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(args.out_png)
    print(f"wrote {args.out_png} rows={len(rows)}")


if __name__ == "__main__":
    main()
