#!/usr/bin/env python3
"""Fit the item animation counters shown by every original garage reference.

For each garage entry of frontend_references.json the original crop of every
animated control is matched against all frames of the item banks (DAT
158..178). The bank a control holds is taken from the newest native capture of
the same checkpoint, which must show some frame of it. Pixels under the game
pointer are ignored. The result is written to the scenario step field
"garage_frames" with --write; without it, differences are only reported.
Needs ignored local captures and build/dev/mcr_frontend_preview_states.
"""

import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import mcr_frontend_parity as parity  # noqa: E402
from mcr_frontend_sequence import ITEM_SIZE, levels, rgb565_levels  # noqa: E402

ROOT = parity.ROOT
SCENARIOS = ROOT / "analysis/qa_harness/scenarios"
BANKS = range(158, 179)
# garage_animated_controls of include/mcr/app/frontend_garage.hpp.
CONTROLS = ((81, 106), (81, 169), (81, 234), (498, 170), (260, 273), (334, 273),
            (171, 169), (298, 73), (152, 82), (428, 82), (428, 263), (152, 263),
            *((22 + 66 * i, 378) for i in range(9)))
POINTER_SIZE = 32


def control_crop(frame, control):
    x, y = CONTROLS[control]
    return levels(frame[y:y + ITEM_SIZE[1], x:x + ITEM_SIZE[0]]).astype(int)


def pointer_shape(states):
    """Pixels any pointer frame touches, from its renders over black and white.

    Offsets are from the mouse position (the DAT 139 hot spot is its corner, as
    the fits in FRONTEND-ANIMATION.md use it).
    """
    return ((states[:, 0] != 0) | (states[:, 1] != 0xffff)).any(0)


def pointer_mask(control, mouse, shape):
    """Pixels of a control that the pointer cannot have covered."""
    x, y = CONTROLS[control]
    width, height = ITEM_SIZE
    mask = np.ones((height, width), bool)
    if mouse:
        for row, column in zip(*np.nonzero(shape)):
            at_y = mouse[1] + row - y
            at_x = mouse[0] + column - x
            if 0 <= at_y < height and 0 <= at_x < width:
                mask[at_y, at_x] = False
    return mask


def differing(target, states, mask, tolerance=1):
    """Differing pixels per frame; one level covers 565 to 888 expansion."""
    return ((np.abs(states - target) > tolerance).any(-1) & mask).sum((1, 2))


def fit_control(original, native, banks, mask):
    """(bank, frame, differing, inexact, ambiguous) or None if no item is drawn.

    The native control identifies the bank: it must equal one of its frames.
    Shaded, empty and box-covered controls equal none and are not animated.
    Frames within one level of each other are separated by the exact pixel
    count; "ambiguous" counts other, visibly different frames that still tie.
    """
    held = [bank for bank, states in banks.items()
            if differing(native, states, True).min() == 0]
    if not held:
        return None
    best = None
    for bank in held:
        states = banks[bank]
        bad = differing(original, states, mask)
        exact = differing(original, states, mask, 0)
        score = bad * (mask.size + 1) + exact
        frame = int(score.argmin())
        if best is None or score[frame] < best[0]:
            others = {states[i].tobytes()
                      for i in np.flatnonzero(score == score[frame])}
            best = (score[frame], bank, frame, int(bad[frame]),
                    int(exact[frame]), len(others) - 1)
    return best[1:]


def format_frames(frames):
    return ",".join(f"{c}:{n}" for c, n in sorted(frames.items()) if n)


def mouse_at(scenario, capture):
    mouse = None
    for step in scenario["steps"]:
        if "x" in step:
            mouse = (step["x"], step["y"])
        if step["capture"] == capture:
            return mouse
    raise ValueError("unknown checkpoint " + capture)


def load_banks(tool, dat, out):
    out.mkdir(parents=True, exist_ok=True)
    banks = {}
    for bank in BANKS:
        path = out / f"{bank}.raw"
        subprocess.run([str(tool), "item", str(dat), str(path), str(bank)], check=True)
        banks[bank] = rgb565_levels(
            np.fromfile(path, "<u2").reshape(-1, ITEM_SIZE[1], ITEM_SIZE[0])).astype(int)
    return banks


def set_step_field(text, capture, value):
    """Set one step's "garage_frames" without reformatting the scenario."""
    data = json.loads(text)
    for step in data["steps"]:
        if step["capture"] == capture:
            if value:
                step["garage_frames"] = value
            else:
                step.pop("garage_frames", None)
    indent = len(re.search(r"\n( +)", text).group(1))
    return json.dumps(data, indent=indent) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--write", action="store_true")
    parser.add_argument("--tool", type=Path,
                        default=ROOT / "build/dev/mcr_frontend_preview_states")
    parser.add_argument("--dat", type=Path,
                        default=ROOT / "extracted/asphalt-duell/datfile.dat")
    args = parser.parse_args()
    out = ROOT / "analysis/raw/qa-harness/frontend-garage-frames"
    banks = load_banks(args.tool, args.dat, out / "states")
    pointer_path = out / "states/pointer.raw"
    subprocess.run([str(args.tool), "pointer", str(args.dat), str(pointer_path)],
                   check=True)
    shape = pointer_shape(np.fromfile(pointer_path, "<u2").reshape(
        -1, 2, POINTER_SIZE, POINTER_SIZE))
    runs = ROOT / "analysis/raw/qa-harness/frontend-scenarios"
    report = {}
    for entry in parity.load_manifest(parity.MANIFEST)["entries"]:
        source = entry["native"]
        if not source or entry["screen"] != "championship_garage":
            continue
        path = SCENARIOS / (source["scenario"] + ".json")
        scenario = json.loads(path.read_text())
        native_path = parity.find_native(runs, source["scenario"], source["capture"])
        if native_path is None:
            print("SKIP", entry["id"], "no native capture")
            continue
        original = np.array(parity.load_original(
            ROOT / entry["original"]["path"], entry["original"]["crop"]))
        native = np.array(Image.open(native_path).convert("RGB"))
        mouse = mouse_at(scenario, source["capture"])
        frames, fits = {}, {}
        for control in range(len(CONTROLS)):
            mask = pointer_mask(control, mouse, shape)
            fit = fit_control(control_crop(original, control),
                              control_crop(native, control), banks, mask)
            if fit is None:
                continue
            fits[control] = dict(zip(("bank", "frame", "differing", "inexact", "ambiguous"), fit))
            frames[control] = fit[1]
        value = format_frames(frames)
        bad = {c: f for c, f in fits.items() if f["differing"] or f["ambiguous"]}
        report[entry["id"]] = {"garage_frames": value, "controls": fits}
        print(entry["id"], f"controls={len(fits)}", value or "-",
              *(f"CHECK {c}: {f}" for c, f in bad.items()))
        if args.write and "MCR_FRONTEND_GARAGE_FRAMES" not in scenario.get("env", {}):
            path.write_text(set_step_field(path.read_text(), source["capture"], value))
    (out / "fits.json").write_text(json.dumps(report, indent=1) + "\n")


if __name__ == "__main__":
    main()
