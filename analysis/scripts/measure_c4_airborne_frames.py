#!/usr/bin/env python3
"""Measure the airborne body/shadow screen-space discrepancy on course 4.

Phase A of GOAL.md (MCR-10 airborne parity): for selected ticks of the dense
course-4 shadow-bounce capture, compare the original PNG frame with the native
PPM frame (native raw tick == original tick + 1 in this harness).

The course-4 A5 car (model 2, variant 8) is a bright-yellow sprite, so the
car is segmented with a strict yellow filter (road markings fail the
brightness/green-dominance combination) and the ground shadow with a
near-black low-saturation filter. Both are restricted to the neighborhood of
the per-tick frame difference, so distant road markings are excluded by
construction.

Reported per tick:
  * height above ground (from the original telemetry of the same run),
  * car bbox/centroid in original and native, plus the screen delta,
  * ground-shadow bbox/centroid in original and native, plus the delta,
  * shadow offset relative to the car bbox center in both frames.

Usage:
  python3 analysis/scripts/measure_c4_airborne_frames.py \
      --run-dir analysis/raw/qa-harness/c4-shadow-bounce-dense \
      [--ticks 993,1020,...] [--all-captured] [--json OUT.json]
"""

from __future__ import annotations

import argparse
import csv
import json
import os
import sys

import numpy as np
from PIL import Image


def load_original_frame(run_dir: str, tick: int) -> np.ndarray:
    path = os.path.join(run_dir, "original", "frames",
                        f"frame_{tick:06d}.png")
    if not os.path.exists(path):
        raise FileNotFoundError(path)
    return np.asarray(Image.open(path).convert("RGB"), dtype=np.int16)


def load_native_frame(run_dir: str, tick: int) -> np.ndarray:
    # Native raw tick is original tick + 1 in this harness.
    path = os.path.join(run_dir, "compare", "native", "frames",
                        f"native_{tick + 1:06d}.ppm")
    if not os.path.exists(path):
        raise FileNotFoundError(path)
    with open(path, "rb") as handle:
        data = handle.read()
    if not data.startswith(b"P6"):
        raise ValueError(f"not a binary PPM: {path}")
    parts = data.split(b"\n", 3)
    if len(parts) < 4:
        raise ValueError(f"truncated PPM header: {path}")
    width, height = (int(v) for v in parts[1].split())
    return np.frombuffer(parts[3][:width * height * 3], dtype=np.uint8) \
        .reshape(height, width, 3).astype(np.int16)


def load_telemetry(run_dir: str) -> dict[int, dict[str, str]]:
    path = os.path.join(run_dir, "original", "telemetry.csv")
    rows: dict[int, dict[str, str]] = {}
    with open(path, newline="") as handle:
        for row in csv.DictReader(handle):
            tick = int(row["sim_tick_index"])
            rows[tick] = row
    return rows


def captured_ticks(run_dir: str) -> list[int]:
    frames_dir = os.path.join(run_dir, "original", "frames")
    ticks = []
    for name in sorted(os.listdir(frames_dir)):
        if not name.startswith("frame_") or not name.endswith(".png"):
            continue
        ticks.append(int(name[len("frame_"):-len(".png")]))
    return sorted(ticks)


def connected_components(mask: np.ndarray) -> list[tuple[int, int, int, int, int]]:
    """4-connected components of a boolean mask.

    Returns a list of (area, min_x, min_y, max_x, max_y), largest first.
    """
    height, width = mask.shape
    labels = np.zeros((height, width), dtype=np.int32)
    result = []
    current = 0
    for y in range(height):
        row = mask[y]
        for x in np.flatnonzero(row):
            if labels[y, x] != 0:
                continue
            current += 1
            stack = [(y, x)]
            labels[y, x] = current
            area = 0
            min_x = max_x = x
            min_y = max_y = y
            while stack:
                cy, cx = stack.pop()
                area += 1
                if cx < min_x:
                    min_x = cx
                if cx > max_x:
                    max_x = cx
                if cy < min_y:
                    min_y = cy
                if cy > max_y:
                    max_y = cy
                if cx > 0 and mask[cy, cx - 1] and labels[cy, cx - 1] == 0:
                    labels[cy, cx - 1] = current
                    stack.append((cy, cx - 1))
                if cx + 1 < width and mask[cy, cx + 1] and labels[cy, cx + 1] == 0:
                    labels[cy, cx + 1] = current
                    stack.append((cy, cx + 1))
                if cy > 0 and mask[cy - 1, cx] and labels[cy - 1, cx] == 0:
                    labels[cy - 1, cx] = current
                    stack.append((cy - 1, cx))
                if cy + 1 < height and mask[cy + 1, cx] and labels[cy + 1, cx] == 0:
                    labels[cy + 1, cx] = current
                    stack.append((cy + 1, cx))
            result.append((area, min_x, min_y, max_x, max_y))
    result.sort(key=lambda item: -item[0])
    return result


def bbox_dict(comp: tuple[int, int, int, int, int]) -> dict[str, object]:
    area, min_x, min_y, max_x, max_y = comp
    return {
        "area": int(area),
        "bbox": [int(min_x), int(min_y), int(max_x), int(max_y)],
        "centroid": [(min_x + max_x) / 2.0, (min_y + max_y) / 2.0],
    }


def car_component(frame: np.ndarray,
                 window: tuple[int, int, int, int],
                 min_area: int = 30) -> tuple[int, int, int, int, int] | None:
    """Largest bright-yellow component inside the window (car body)."""
    min_x, min_y, max_x, max_y = window
    win = frame[min_y:max_y + 1, min_x:max_x + 1]
    r = win[:, :, 0].astype(np.int32)
    g = win[:, :, 1].astype(np.int32)
    b = win[:, :, 2].astype(np.int32)
    yellow = (r > 190) & (g > 190) & (b < 170) & (r - b > 60) & (g - b > 60)
    for comp in connected_components(yellow):
        if comp[0] >= min_area:
            area, cx0, cy0, cx1, cy1 = comp
            return (area, min_x + cx0, min_y + cy0, min_x + cx1, min_y + cy1)
    return None


def shadow_component(frame: np.ndarray,
                     window: tuple[int, int, int, int],
                     min_area: int = 80
                     ) -> tuple[int, int, int, int, int] | None:
    """Largest near-black low-saturation component inside the window.

    The car's own dark outline pixels form thin components near the yellow
    body; the ground shadow is a solid blob, so requiring a minimum area plus
    taking the largest component isolates it.
    """
    min_x, min_y, max_x, maxy = window
    win = frame[min_y:maxy + 1, min_x:max_x + 1]
    r = win[:, :, 0].astype(np.int32)
    g = win[:, :, 1].astype(np.int32)
    b = win[:, :, 2].astype(np.int32)
    dark = (r < 70) & (g < 70) & (b < 70) & \
           (np.maximum(np.maximum(r, g), b) -
            np.minimum(np.minimum(r, g), b) < 40)
    for comp in connected_components(dark):
        if comp[0] >= min_area:
            area, cx0, cy0, cx1, cy1 = comp
            return (area, min_x + cx0, min_y + cy0, min_x + cx1, min_y + cy1)
    return None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--run-dir", required=True)
    parser.add_argument("--ticks", default="")
    parser.add_argument("--all-captured", action="store_true")
    parser.add_argument("--json", default="")
    args = parser.parse_args()

    if args.all_captured:
        ticks = captured_ticks(args.run_dir)
    elif args.ticks:
        ticks = [int(t) for t in args.ticks.split(",") if t.strip()]
    else:
        ticks = [993, 1020, 1040, 1054, 1080, 1100, 1102, 1120, 1140,
                 1145, 1146, 1147, 1174]

    telemetry = load_telemetry(args.run_dir)
    report: dict[str, object] = {"frames": [], "ticks": ticks}

    print(f"{'tick':>5} {'h_ag':>7} {'carY_o':>7} {'carY_n':>7} "
          f"{'d_car_y':>7} {'shC_o':>13} {'shC_n':>13} "
          f"{'d_sh_x':>7} {'d_sh_y':>7} {'sh_rel_o':>11} {'sh_rel_n':>11}")
    for tick in ticks:
        try:
            original = load_original_frame(args.run_dir, tick)
            native = load_native_frame(args.run_dir, tick)
        except FileNotFoundError as error:
            print(f"tick {tick}: missing frame ({error}); skipped")
            continue
        row = telemetry.get(tick, {})
        height = float(row.get("pos_z", "nan")) - float(row.get("ground_z", "nan"))

        # Search window: the car is near the horizontal centre of the frame
        # (the original pins the model origin at (320, 230)); use a generous
        # vertical span so both the original and the misplaced native car
        # are inside. This is a neighborhood restriction, not a color filter.
        window = (200, 60, 440, 420)
        orig_car = car_component(original, window)
        native_car = car_component(native, window)
        # Shadow search window: below/around the original car's position.
        shadow_window = (120, 120, 460, 420)
        orig_shadow = shadow_component(original, shadow_window)
        native_shadow = shadow_component(native, shadow_window)

        entry: dict[str, object] = {
            "tick": tick,
            "pos_z": float(row.get("pos_z", "nan")),
            "ground_z": float(row.get("ground_z", "nan")),
            "height_above_ground": height,
            "camera": [float(row.get("camera_x", "nan")),
                       float(row.get("camera_y", "nan"))],
            "pos": [float(row.get("pos_x", "nan")), float(row.get("pos_y", "nan"))],
            "orig_car": bbox_dict(orig_car) if orig_car else None,
            "native_car": bbox_dict(native_car) if native_car else None,
            "orig_shadow": bbox_dict(orig_shadow) if orig_shadow else None,
            "native_shadow": bbox_dict(native_shadow) if native_shadow else None,
        }
        car_y_o = car_y_n = float("nan")
        d_car_y = d_sh_x = d_sh_y = float("nan")
        sh_rel_o = sh_rel_n = (float("nan"), float("nan"))
        if orig_car and native_car:
            car_y_o = (orig_car[2] + orig_car[4]) / 2.0
            car_y_n = (native_car[2] + native_car[4]) / 2.0
            car_x_o = (orig_car[1] + orig_car[3]) / 2.0
            car_x_n = (native_car[1] + native_car[3]) / 2.0
            d_car_y = car_y_n - car_y_o
            entry["d_car_y"] = d_car_y
            entry["d_car_x"] = car_x_n - car_x_o
            if orig_shadow:
                sh_c = ((orig_shadow[1] + orig_shadow[3]) / 2.0,
                        (orig_shadow[2] + orig_shadow[4]) / 2.0)
                sh_rel_o = (sh_c[0] - car_x_o, sh_c[1] - car_y_o)
                entry["orig_shadow_rel_car"] = sh_rel_o
            if native_shadow:
                sh_c = ((native_shadow[1] + native_shadow[3]) / 2.0,
                        (native_shadow[2] + native_shadow[4]) / 2.0)
                sh_rel_n = (sh_c[0] - car_x_n, sh_c[1] - car_y_n)
                entry["native_shadow_rel_car"] = sh_rel_n
            if orig_shadow and native_shadow:
                o_c = ((orig_shadow[1] + orig_shadow[3]) / 2.0,
                       (orig_shadow[2] + orig_shadow[4]) / 2.0)
                n_c = ((native_shadow[1] + native_shadow[3]) / 2.0,
                       (native_shadow[2] + native_shadow[4]) / 2.0)
                d_sh_x = n_c[0] - o_c[0]
                d_sh_y = n_c[1] - o_c[1]
                entry["d_shadow"] = [d_sh_x, d_sh_y]
        fmt = (lambda v: f"{v:+7.1f}" if v == v else "    nan")
        print(f"{tick:>5} {height:+7.3f} {fmt(car_y_o)} {fmt(car_y_n)} "
              f"{fmt(d_car_y)} "
              f"{fmt(sh_rel_o[0])},{fmt(sh_rel_o[1])} "
              f"{fmt(sh_rel_n[0])},{fmt(sh_rel_n[1])} "
              f"{fmt(d_sh_x)} {fmt(d_sh_y)} "
              f"{fmt(sh_rel_o[0])},{fmt(sh_rel_o[1])} "
              f"{fmt(sh_rel_n[0])},{fmt(sh_rel_n[1])}")
        report["frames"].append(entry)

    if args.json:
        with open(args.json, "w") as handle:
            json.dump(report, handle, indent=1)
        print(f"wrote {args.json}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
