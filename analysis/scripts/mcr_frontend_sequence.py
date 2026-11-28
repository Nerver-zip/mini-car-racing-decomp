#!/usr/bin/env python3
"""Fit original preview frames against every native animation state.

Inputs are ignored local captures and raw native renders: course states as
35 x 256 images of 256x128 RGB565 (reverse flag, then phase / 2), car states
as 360 RGBA images of 171x93 per model. Each frame is matched to its closest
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
    for course in range(35):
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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--course-states", type=Path)
    parser.add_argument("--car-states", type=Path)
    parser.add_argument("--output", type=Path)
    parser.add_argument("frames", nargs="+", type=Path)
    args = parser.parse_args()
    course = car = None
    if args.course_states:
        course = np.fromfile(args.course_states, "<u2").reshape(-1, 128, 256)
    if args.car_states:
        car = np.fromfile(args.car_states, np.uint8).reshape(360, 93, 171, 4)
    results = []
    for path in args.frames:
        frame = np.array(Image.open(path).convert("RGB"))[:480, :640]
        entry = {"frame": path.name}
        if course is not None:
            entry["course"] = fit_course(frame, course)
        if car is not None:
            entry["car"] = fit_car(frame, car)
        results.append(entry)
        print(json.dumps(entry))
    if args.output:
        args.output.write_text(json.dumps(results, indent=1) + "\n")


if __name__ == "__main__":
    main()
