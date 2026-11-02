#!/usr/bin/env python3
"""Render an eight-row contact sheet from an isolated picker probe report."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


REPO = Path(__file__).resolve().parents[2]
VIEWPORT = (640, 480)
THUMBNAIL = (320, 240)
CELL_WIDTH = 320
CELL_HEIGHT = 300
MARGIN = 24
GAP = 16
LABELS = (
    "Micro",
    "Kleinwagen",
    "Straßenkreuzer",
    "Kleinlaster",
    "Transporter",
    "Multi",
    "Meloreas",
    "Hengst",
)


def load_font(size: int, bold: bool = False):
    names = (
        ("DejaVuSans-Bold.ttf", "LiberationSans-Bold.ttf")
        if bold
        else ("DejaVuSans.ttf", "LiberationSans-Regular.ttf")
    )
    for directory in (
        Path("/usr/share/fonts/truetype/dejavu"),
        Path("/usr/share/fonts/truetype/liberation2"),
    ):
        for name in names:
            candidate = directory / name
            if candidate.is_file():
                return ImageFont.truetype(str(candidate), size)
    return ImageFont.load_default()


def digest(path: Path) -> str:
    value = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            value.update(block)
    return value.hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--probe-json", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()

    report = json.loads(args.probe_json.read_text(encoding="utf-8"))
    captures = report.get("captures", [])
    if len(captures) != 8 or report.get("sampled_model_rows") != list(range(8)):
        raise SystemExit("probe report must contain all eight picker rows")
    run_directory = Path(report["run_dir"])
    width = 2 * MARGIN + 4 * CELL_WIDTH + 3 * GAP
    height = 84 + 2 * CELL_HEIGHT + GAP + 62
    sheet = Image.new("RGB", (width, height), (15, 23, 42))
    draw = ImageDraw.Draw(sheet)
    title_font = load_font(24, bold=True)
    label_font = load_font(16, bold=True)
    detail_font = load_font(11)
    foot_font = load_font(12)
    draw.text((MARGIN, 18), "Live picker rows and material selections", font=title_font, fill=(241, 245, 249))
    draw.text(
        (MARGIN, 52),
        "Eight isolated game captures; renderer memory sampled after each screenshot stabilized",
        font=detail_font,
        fill=(189, 199, 214),
    )

    for item in captures:
        row = int(item["expected_row"])
        state = item.get("renderer_state", {})
        label = LABELS[row]
        if state.get("selected_row") != row:
            raise SystemExit(f"capture {row} selected row {state.get('selected_row')}")
        if item.get("expected_visible_label") != label:
            raise SystemExit(f"capture {row} label does not match the pinned row table")
        if state.get("exact_variant_matches_all_textures") != [8]:
            raise SystemExit(f"capture {row} does not uniquely match variant 8")
        screenshot = run_directory / f"picker-{item['second']}s.png"
        if digest(screenshot) != item.get("screenshot_sha256"):
            raise SystemExit(f"capture {row} screenshot hash mismatch")
        with Image.open(screenshot) as source:
            if source.width < VIEWPORT[0] or source.height < VIEWPORT[1]:
                raise SystemExit(f"capture {row} is smaller than the 640x480 game viewport")
            thumbnail = source.convert("RGB").crop((0, 0, *VIEWPORT)).resize(
                THUMBNAIL, Image.Resampling.LANCZOS
            )

        x = MARGIN + (row % 4) * (CELL_WIDTH + GAP)
        y = 84 + (row // 4) * (CELL_HEIGHT + GAP)
        draw.rounded_rectangle(
            (x, y, x + CELL_WIDTH, y + CELL_HEIGHT),
            radius=8,
            fill=(30, 41, 59),
            outline=(71, 85, 105),
            width=2,
        )
        draw.text((x + 8, y + 5), f"Row {row} | {label}", font=label_font, fill=(241, 245, 249))
        resource_id = int(report["model_dat_ids_by_row"][str(row)][8])
        texture_count = int(state["descriptor_count"])
        draw.text(
            (x + 8, y + 27),
            f"DAT {resource_id} | variant 8 exact | {texture_count}/{texture_count} textures",
            font=detail_font,
            fill=(189, 199, 214),
        )
        angle_raw = int(state["angle_raw_unsigned_degrees"])
        angle_mod = int(state["angle_modulo_360"])
        suppressed = int(state["row_run_summary"]["rows_suppressed_by_mask"])
        readable = int(state["row_run_summary"]["readable_rows"])
        mask = state["visibility_mask"]
        draw.text(
            (x + 8, y + 45),
            f"angle {angle_raw} -> {angle_mod} deg | mask {mask} | {readable} rows / {suppressed} suppressed",
            font=detail_font,
            fill=(189, 199, 214),
        )
        sheet.paste(thumbnail, (x, y + 60))

    footer_y = height - 48
    draw.text(
        (MARGIN, footer_y),
        "All eight rows matched variant 8 by exact live indexed-sample bytes; picker run flags were zero under mask 0x6.",
        font=foot_font,
        fill=(226, 232, 240),
    )
    draw.text(
        (MARGIN, footer_y + 20),
        "Captures and process reads are near-synchronous, not frame-locked. The course visibility map remains unlinked.",
        font=detail_font,
        fill=(189, 199, 214),
    )

    output = args.output if args.output.is_absolute() else REPO / args.output
    if not output.resolve().is_relative_to((REPO / "analysis/raw").resolve()):
        raise SystemExit("output must stay under ignored analysis/raw/")
    output.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(output, optimize=True)
    print(f"wrote {output}")
    print(f"sha256 {digest(output)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
