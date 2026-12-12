#!/usr/bin/env python3
"""Full-viewport RGB565 comparison for the EMP Missile hit fixture (MCR-13).

The Original two-driver presentation has two 640x220 viewports. Two views are
compared with the native single-view renderer, each at matched ticks:

  p1  Original pre-HUD upper viewport (P1 view, rows 0..219; no HUD). Native is the
      subject-view render (MCR_QA_FUN_CAMERA_SUBJECT=1), whose target anchor sits at
      native row 230; the Original view centre is row 110, so native row = Original
      row + 120. Every pixel of the viewport is compared (no mask).
  p0  Original post-HUD P0 viewport (rows 20..239). The pre-HUD lower viewport is
      incomplete in the retained Original captures, so the post-HUD frame is used.
      Native is the default render with MCR_QA_CAPTURE_PRE_HUD=1 (no HUD), so
      native row = Original row + 100. Mismatches inside the three HUD boxes
      (position label, points counter, target arrow) are counted separately; all
      mismatches outside them are scene mismatches.

Inputs are ignored local captures under analysis/raw/qa-harness. The script exits
77 when they are absent, so it can serve as an asset-gated CTest. It never writes
into the Original capture directories.

Usage:
  fun_fullframe_compare.py [--view p0|p1|both] [--out-dir DIR] [--check]
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import TYPE_CHECKING

# A checkout without the private captures needs only the standard library.
if TYPE_CHECKING:
    import numpy as np

ROOT = Path(__file__).resolve().parents[2]
QA = ROOT / "analysis/raw/qa-harness"
SKIP = 77
DEFAULT_ORIGINAL = QA / "mcr13-r161-emp-impact-same-model/qa-io"
DEFAULT_NATIVE_P0 = QA / "mcr13-r187-emp-wheel-byte"
DEFAULT_NATIVE_P1 = QA / "mcr13-fullframe-p1-subject"
DEFAULT_OUT = ROOT / "analysis/raw/pr-evidence/mcr13-fullframe"
# Original tick, native tick: the pairs used by the EMP evidence notes.
TICKS = ((529, 425), (530, 426), (534, 430), (538, 434), (545, 441), (560, 456), (579, 475))
# P0 viewport coordinates (x0, y0, x1, y1), half-open. Mismatch extents observed on
# all seven ticks lie inside these boxes: the "1ST" label, the "PTS" counter and the
# target arrow, which the native pre-HUD capture does not draw.
HUD_BOXES = ((130, 0, 195, 42), (530, 0, 590, 26), (60, 170, 125, 220))
VIEW_HEIGHT = 220
WIDTH = 640
NATIVE_ROWS = slice(120, 340)  # native rows of both viewports (anchor at native row 230)
SEARCH_X = 4
SEARCH_Y = 6


def load_rgb(path: Path) -> np.ndarray:
    import numpy as np
    from PIL import Image

    return np.asarray(Image.open(path).convert("RGB"))


def rgb565(rgb: np.ndarray) -> np.ndarray:
    import numpy as np

    value = rgb.astype(np.uint16)
    return ((value[..., 0] >> 3) << 11) | ((value[..., 1] >> 2) << 5) | (value[..., 2] >> 3)


def hud_mask() -> np.ndarray:
    import numpy as np

    mask = np.zeros((VIEW_HEIGHT, WIDTH), dtype=bool)
    for x0, y0, x1, y1 in HUD_BOXES:
        mask[y0:y1, x0:x1] = True
    return mask


def original_window(view: str, original: Path, tick: int) -> np.ndarray:
    if view == "p1":
        return load_rgb(original / "frames" / f"frame_{tick:06}.ppm")[0:VIEW_HEIGHT]
    return load_rgb(original / "frames_full" / f"frame_full_{tick:06}.ppm")[20:20 + VIEW_HEIGHT]


def native_window(native: Path, tick: int) -> np.ndarray:
    return load_rgb(native / f"deathmatch-track-0-tick-{tick}.png")[NATIVE_ROWS]


def compare(orig: np.ndarray, nat: np.ndarray, dx: int, dy: int) -> np.ndarray:
    """Mismatch map where native pixel (x + dx, y + dy) is compared with orig (x, y)."""
    import numpy as np

    diff = np.zeros(orig.shape[:2], dtype=bool)
    x0, x1 = max(0, -dx), min(WIDTH, WIDTH - dx)
    y0, y1 = max(0, -dy), min(VIEW_HEIGHT, nat.shape[0] - dy)
    diff[:, :] = True  # pixels without a native counterpart count as mismatches
    diff[y0:y1, x0:x1] = orig[y0:y1, x0:x1] != nat[y0 + dy:y1 + dy, x0 + dx:x1 + dx]
    return diff


def best_alignment(orig: np.ndarray, nat: np.ndarray) -> tuple[int, int, int]:
    best = None
    for dy in range(-SEARCH_Y, SEARCH_Y + 1):
        for dx in range(-SEARCH_X, SEARCH_X + 1):
            count = int(compare(orig, nat, dx, dy).sum())
            if best is None or count < best[0]:
                best = (count, dx, dy)
    assert best is not None
    return best


def save_images(out: Path, stem: str, view: str, orig_rgb: np.ndarray, nat_rgb: np.ndarray,
                diff: np.ndarray, hud: np.ndarray) -> None:
    import numpy as np
    from PIL import Image

    out.mkdir(parents=True, exist_ok=True)
    Image.fromarray(orig_rgb).save(out / f"{stem}-original.png")
    Image.fromarray(nat_rgb).save(out / f"{stem}-native.png")
    panel = np.zeros((VIEW_HEIGHT, WIDTH, 3), dtype=np.uint8)
    if view == "p0":
        panel[diff & hud] = (255, 255, 0)
        panel[diff & ~hud] = (255, 0, 255)
        for x0, y0, x1, y1 in HUD_BOXES:
            panel[y0:y1, x0] = panel[y0:y1, x1 - 1] = (0, 255, 255)
            panel[y0, x0:x1] = panel[y1 - 1, x0:x1] = (0, 255, 255)
    else:
        panel[diff] = (255, 0, 255)
    Image.fromarray(panel).save(out / f"{stem}-diff.png")


def run_view(view: str, original: Path, native: Path, out: Path | None, results: dict,
             ticks: tuple = TICKS, prefix: str = "") -> int:
    failures = 0
    hud = hud_mask()
    nominal = "Original row + 120" if view == "p1" else "Original row + 100 (post-HUD)"
    print(f"view={view} nominal native alignment: native row = {nominal}; both windows cropped")
    rows = []
    for ot, nt in ticks:
        orig_rgb = original_window(view, original, ot)
        nat_rgb = native_window(native, nt)
        orig565 = rgb565(orig_rgb)
        nat565 = rgb565(nat_rgb)
        # Both windows are already cropped to the nominal alignment, so the reported
        # mismatch is taken at shift (0, 0); the search only checks for a better shift.
        diff = compare(orig565, nat565, 0, 0)
        best_count, best_dx, best_dy = best_alignment(orig565, nat565)
        inside = int((diff & hud).sum())
        outside = int((diff & ~hud).sum())
        total = int(diff.sum())
        if view == "p1":
            outside = total
            inside = 0
        rows.append({"original_tick": ot, "native_tick": nt, "mismatch_total": total,
                     "mismatch_in_hud_boxes": inside, "mismatch_scene": outside,
                     "best_alignment": [best_dx, best_dy], "best_alignment_mismatch": best_count})
        print(f"  Original={ot} native={nt} total={total}/{diff.size} "
              f"hud_boxes={inside} scene={outside} best_offset=({best_dx},{best_dy}) "
              f"best_mismatch={best_count}")
        if outside:
            failures += 1
        if out is not None:
            save_images(out, f"{prefix}{view}-tick-{ot}-native{nt}", view, orig_rgb, nat_rgb, diff, hud)
    results[view] = rows
    return failures


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--view", choices=("p0", "p1", "both"), default="both")
    parser.add_argument("--original", type=Path, default=DEFAULT_ORIGINAL)
    parser.add_argument("--native-p0", type=Path, default=DEFAULT_NATIVE_P0)
    parser.add_argument("--native-p1", type=Path, default=DEFAULT_NATIVE_P1)
    parser.add_argument("--out-dir", type=Path, default=DEFAULT_OUT)
    parser.add_argument("--no-images", action="store_true", help="do not write PNG evidence")
    parser.add_argument("--pairs", default="",
                        help="Original:native tick pairs, e.g. 505:401,530:426 (default: EMP pairs)")
    parser.add_argument("--prefix", default="", help="prefix for PNG and summary names (default: none)")
    parser.add_argument("--check", action="store_true",
                        help="exit non-zero when a scene mismatch remains (for CTest)")
    args = parser.parse_args()

    needed = [args.original / "frames", args.original / "frames_full"]
    views = ["p0", "p1"] if args.view == "both" else [args.view]
    if "p0" in views:
        needed.append(args.native_p0)
    if "p1" in views:
        needed.append(args.native_p1)
    missing = [str(path) for path in needed if not path.is_dir()]
    if missing:
        print("skipped: local capture missing: " + ", ".join(missing))
        return SKIP

    ticks = TICKS
    if args.pairs:
        ticks = tuple(tuple(int(v) for v in pair.split(":")) for pair in args.pairs.split(","))
    out = None if args.no_images else args.out_dir
    results: dict = {}
    failures = 0
    for view in views:
        native = args.native_p0 if view == "p0" else args.native_p1
        failures += run_view(view, args.original, native, out, results, ticks, args.prefix)
    if out is not None:
        out.mkdir(parents=True, exist_ok=True)
        (out / f"{args.prefix}summary.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")
    if args.check and failures:
        print(f"FAIL: scene mismatches remain in {failures} frame(s)")
        return 1
    print("PASS" if not failures else "reported (no --check)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
