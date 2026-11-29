#!/usr/bin/env python3
"""Fit original preview frames against every native animation state.

Inputs are ignored local captures and raw native renders: course states as
35 x 256 images of 256x128 RGB565 (reverse flag, then phase / 2), car states
as 360 RGBA images of 171x93 per model, garage item banks as 64x48 RGB565
frames (one file per bank) and pointer frames as 32x32 RGB565 pairs over black
and white (tools/frontend_preview_states.cpp writes all four). The panel
slide-in frames come from the native app itself (MCR_FRONTEND_SLIDE_DIR). With burst logs
of the headless runner, item and pointer frame indices are also fitted to the
original's 50 ms counter. Each frame is matched to its closest
state; the report gives the differing pixel counts and the fitted sequence.
"""

import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image

COURSE_ORIGIN = (354, 87)
CAR_ORIGIN = (412, 248)
CAR_ROWS = 84  # rows above the price plate


def levels(rgb):
    return np.stack([rgb[..., 0] >> 3, rgb[..., 1] >> 2, rgb[..., 2] >> 3], -1)


def rgb565_levels(words):
    return np.stack([(words >> 11) & 31, (words >> 5) & 63, words & 31], -1)


def fit_course(frame, states):
    x, y = COURSE_ORIGIN
    target = levels(frame[y:y + 128, x:x + 256]).astype(int)
    best = None
    for course in range(len(states) // 256):
        block = rgb565_levels(states[course * 256:(course + 1) * 256]).astype(int)
        # One level of tolerance covers the display's 565 to 888 expansion.
        bad = (np.abs(block - target) > 1).any(-1).sum((1, 2))
        at = int(bad.argmin())
        if best is None or bad[at] < best["differing"]:
            best = {"course": course, "reverse": at // 128,
                    "phase": at % 128 * 2, "differing": int(bad[at])}
        if best["differing"] == 0:
            break
    return best


def fit_car(frame, states):
    x, y = CAR_ORIGIN
    target = levels(frame[y:y + CAR_ROWS, x:x + 171])
    bad = (levels(states[:, :CAR_ROWS, :, :3]) != target).any(-1).sum((1, 2))
    angle = int(bad.argmin())
    return {"angle": angle, "differing": int(bad[angle]),
            "car_pixels": int((target > 1).any(-1).sum())}


ITEM_SIZE = (64, 48)
TICK_MS = 50


def fit_item(frame, banks, origin, pointer_budget=400):
    x, y = origin
    w, h = ITEM_SIZE
    target = levels(frame[y:y + h, x:x + w]).astype(int)
    best = None
    for name, states in banks.items():
        block = rgb565_levels(states).astype(int)
        bad = (np.abs(block - target) > 1).any(-1).sum((1, 2))
        at = int(bad.argmin())
        if best is None or bad[at] < best["differing"]:
            # Banks repeat images, so keep every equally good index.
            best = {"bank": name, "frame": at, "frames": len(states),
                    "equal": np.flatnonzero(bad == bad[at]).tolist(),
                    "differing": int(bad[at])}
    best["matched"] = best["differing"] <= pointer_budget
    return best


def fit_pointer(frame, states, mouse):
    x, y = mouse
    # Pad so a pointer clipped by the screen edge keeps its shape.
    padded = np.pad(frame, ((0, 32), (0, 32), (0, 0)))
    target = levels(padded[y:y + 32, x:x + 32]).astype(int)
    visible = np.zeros((32, 32), bool)
    visible[:frame.shape[0] - y, :frame.shape[1] - x] = True
    black = rgb565_levels(states[:, 0]).astype(int)
    white = states[:, 1]
    opaque = (states[:, 0] == white) & visible  # alpha 7 over any scene
    bad = ((np.abs(black - target) > 1).any(-1) & opaque).sum((1, 2))
    at = int(bad.argmin())
    return {"frame": at, "differing": int(bad[at]),
            "opaque": int(opaque[at].sum()),
            "equal": np.flatnonzero(bad == bad[at]).tolist(),
            # A capture between restoring and redrawing the pointer misses it.
            "matched": bool(bad[at] * 10 <= opaque[at].sum())}


def load_frame(path):
    return np.array(Image.open(path).convert("RGB"))[:480, :640]


def slide_states(directory, screen):
    return np.stack([levels(load_frame(directory / f"{screen}-{step}.bmp"))
                     for step in range(11)]).astype(int)


def fit_slide(frame, states, width):
    """Closest slide step over the panel's rows, and what differs there."""
    target = levels(frame[:, :width]).astype(int)
    bad = (np.abs(states[:, :, :width] - target) > 1).any(-1)
    counts = bad.sum((1, 2))
    step = int(counts.argmin())
    rows, columns = np.nonzero(bad[step])
    box = ([int(columns.min()), int(rows.min()),
            int(columns.max()), int(rows.max())] if len(rows) else None)
    return {"step": step, "differing": int(counts[step]), "box": box}


def capture_times(logs):
    """Midpoint in milliseconds of every capture named in the runner logs."""
    times = {}
    for log in logs:
        name = started = None
        for line in log.read_text().splitlines():
            key, _, value = line.partition("=")
            if key == "capture_path":
                name = Path(value).name
            elif key == "capture_started_wall_clock_ns":
                started = int(value)
            elif key == "capture_finished_wall_clock_ns" and name:
                times[name] = (started + int(value)) / 2e6
    return times


def fit_rate(samples):
    """Counter period in ms that best explains (time_ms, candidates, count).

    Tries periods 20..200 ms and every phase; a sample agrees when the modelled
    frame is within one tick of a candidate (capture takes about one tick).
    """
    best = None
    start = samples[0][0]
    for period in np.arange(20.0, 200.5, 0.5):
        for phase in range(samples[0][2] * 4):
            error = 0
            for time, equal, count in samples:
                model = int((time - start) / period + phase / 4) % count
                error += min(min((model - e) % count, (e - model) % count)
                             for e in equal) ** 2
            if best is None or error < best[0]:
                best = (error, float(period))
    return {"period_ms": best[1], "samples": len(samples),
            "rms_ticks": float((best[0] / len(samples)) ** 0.5)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--course-states", type=Path)
    parser.add_argument("--car-states", type=Path)
    parser.add_argument("--item-states", type=Path, nargs="+")
    parser.add_argument("--item-origin", type=int, nargs=2, metavar=("X", "Y"))
    parser.add_argument("--pointer-states", type=Path)
    parser.add_argument("--mouse", type=int, nargs=2, metavar=("X", "Y"))
    parser.add_argument("--burst-logs", type=Path, nargs="+", default=[])
    parser.add_argument("--slide-dir", type=Path)
    parser.add_argument("--slide-screen", default="options")
    parser.add_argument("--slide-width", type=int, default=205)
    parser.add_argument("--mtimes", action="store_true")
    parser.add_argument("--output", type=Path)
    parser.add_argument("frames", nargs="+", type=Path)
    args = parser.parse_args()
    course = car = None
    if args.course_states:
        course = np.fromfile(args.course_states, "<u2").reshape(-1, 128, 256)
    if args.car_states:
        car = np.fromfile(args.car_states, np.uint8).reshape(360, 93, 171, 4)
    banks = pointer = None
    if args.item_states:
        banks = {p.stem: np.fromfile(p, "<u2").reshape(-1, 48, 64)
                 for p in args.item_states}
    if args.pointer_states:
        pointer = np.fromfile(args.pointer_states, "<u2").reshape(-1, 2, 32, 32)
    slide = None
    if args.slide_dir:
        slide = slide_states(args.slide_dir, args.slide_screen)
    times = capture_times(args.burst_logs)
    if args.mtimes:  # native captures are timed by their file
        args.frames.sort(key=lambda p: p.stat().st_mtime_ns)
        times = {p.name: p.stat().st_mtime_ns / 1e6 for p in args.frames}
    samples = {"item": [], "pointer": []}
    results = []
    for path in args.frames:
        frame = np.array(Image.open(path).convert("RGB"))[:480, :640]
        entry = {"frame": path.name}
        if course is not None:
            entry["course"] = fit_course(frame, course)
        if car is not None:
            entry["car"] = fit_car(frame, car)
        if banks is not None:
            entry["item"] = fit_item(frame, banks, args.item_origin)
            if path.name in times and entry["item"]["matched"]:
                samples["item"].append((times[path.name], entry["item"]["equal"],
                                        entry["item"]["frames"]))
        if pointer is not None:
            entry["pointer"] = fit_pointer(frame, pointer, args.mouse)
            if path.name in times and entry["pointer"]["matched"]:
                samples["pointer"].append(
                    (times[path.name], entry["pointer"]["equal"], len(pointer)))
        if slide is not None:
            entry["slide"] = fit_slide(frame, slide, args.slide_width)
            if path.name in times:
                entry["slide"]["time_ms"] = times[path.name]
        results.append(entry)
        print(json.dumps(entry))
    for kind, series in samples.items():
        if len(series) > 2:
            entry = {kind + "_rate": fit_rate(series)}
            results.append(entry)
            print(json.dumps(entry))
    if args.output:
        args.output.write_text(json.dumps(results, indent=1) + "\n")


if __name__ == "__main__":
    main()
