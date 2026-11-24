#!/usr/bin/env python3
"""Measure the MCR-11.1 starting-lamp fit on valid-start full frames.

The original valid-start capture stores full 640x480 frames at sim ticks
0/120/240/359 (stage 0, stage 1 red, stage 2 red+yellow, stage 3 green). The
comparison runner writes native frames at original tick + 1.

The lamp footprint is the union of the 11x11 boxes around the four measured
gantry light points, restricted to pixels that change between the no-lamp
frame (tick 0) and the lamp frame. MAE is measured over that footprint only,
so the scene/background residual does not dominate the number.

Usage:
    python3 analysis/scripts/measure_mcr111_lamps.py \
        --original-run analysis/raw/qa-harness/hud-valid-start \
        --out-dir /tmp/mcr111-lamps
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image

# Measured original lamp centres (11x11 footprint, radius 5).
RED_CENTRES = ((301, 96), (316, 101), (337, 111), (355, 115))
GREEN_CENTRES = ((302, 117), (317, 122), (340, 130), (355, 135))


def load(path: Path) -> np.ndarray:
    with Image.open(path) as image:
        return np.asarray(image.convert("RGB")).astype(np.int16)


def footprint_metric(original: np.ndarray, native: np.ndarray,
                     background: np.ndarray, centres, radius: int = 5):
    diffs = []
    for cx, cy in centres:
        for y in range(cy - radius, cy + radius + 1):
            for x in range(cx - radius, cx + radius + 1):
                if np.abs(original[y, x] - background[y, x]).max() <= 12:
                    continue
                diffs.append(np.abs(original[y, x] - native[y, x]))
    data = np.asarray(diffs)
    if data.size == 0:
        return {"pixels": 0, "mae": None, "exact_fraction": None}
    exact = (data.max(axis=1) == 0).mean()
    return {
        "pixels": int(data.shape[0]),
        "mae": float(data.mean()),
        "exact_fraction": float(exact),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--original-run", type=Path, required=True)
    parser.add_argument("--out-dir", type=Path, required=True)
    parser.add_argument("--stage1-tick", type=int, default=120)
    parser.add_argument("--stage3-tick", type=int, default=359)
    args = parser.parse_args()

    frames = args.original_run / "frames_full"
    native = args.out_dir / "native" / "frames"
    background = load(frames / "frame_full_000000.png")

    report = {}
    for name, tick, native_tick, centres in (
        ("red_stage1", args.stage1_tick, args.stage1_tick + 1, RED_CENTRES),
        ("green_stage3", args.stage3_tick, args.stage3_tick + 1, GREEN_CENTRES),
    ):
        original = load(frames / f"frame_full_{tick:06d}.png")
        native_image = load(native / f"native_{native_tick:06d}.ppm")
        report[name] = footprint_metric(
            original, native_image, background, centres)
        print(
            f"{name}: footprint pixels {report[name]['pixels']}  "
            f"MAE {report[name]['mae']:.3f}  "
            f"exact {report[name]['exact_fraction'] * 100.0:.1f}%")

    (args.out_dir / "lamp_compare.json").write_text(
        json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
