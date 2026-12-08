#!/usr/bin/env python3
"""Readiness gate for one scripted click on the isolated headless runner (MCR-13 round 11).

Called by mcr03-headless-session.sh before a gated click. It polls the root window of the
private Xvfb display (`import -window root`) and compares its 128x96 grayscale thumbnail with
a reference thumbnail (mean absolute difference below MEAN_TOLERANCE). The reference
`@visible` instead waits for a drawn, non-dark frame (mean luminance at least VISIBLE_MIN).
Exit status 0 when the gate matched, 1 on timeout. The caller clicks in both cases; the
outcome is appended to the gate log so a fallback click is visible in the evidence.

Offline test mode (no display access):
  mcr03-gate-wait.py REF TIMEOUT LOG LABEL --source-ppm FILE
Usage in the session:
  mcr03-gate-wait.py REF TIMEOUT LOG LABEL
"""

from __future__ import annotations

import argparse
import io
import subprocess
import sys
import time

from PIL import Image, ImageChops, ImageStat

W, H = 128, 96
MEAN_TOLERANCE = 6.0  # mean absolute grayscale difference (0..255) on the thumbnail
VISIBLE_MIN = 12.0  # mean luminance of a drawn frame
POLL_S = 0.5


def thumbnail(image: Image.Image) -> Image.Image:
    return image.convert("L").resize((W, H), Image.BILINEAR)


def grab_root() -> Image.Image:
    raw = subprocess.run(["import", "-window", "root", "-depth", "8", "ppm:-"],
                         check=True, capture_output=True, timeout=8).stdout
    return thumbnail(Image.open(io.BytesIO(raw)))


def load_reference(path: str) -> Image.Image:
    data = open(path, "rb").read()
    if len(data) != W * H:
        raise SystemExit(f"reference {path} has {len(data)} bytes, expected {W * H}")
    return Image.frombytes("L", (W, H), data)


def measure(frame: Image.Image, ref: Image.Image | None) -> tuple[float, bool]:
    if ref is None:
        mean = ImageStat.Stat(frame).mean[0]
        return mean, mean >= VISIBLE_MIN
    dist = ImageStat.Stat(ImageChops.difference(frame, ref)).mean[0]
    return dist, dist < MEAN_TOLERANCE


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("reference")
    ap.add_argument("timeout", type=float)
    ap.add_argument("log")
    ap.add_argument("label")
    ap.add_argument("--source-ppm", default=None, help="offline test: read this image instead of the display")
    args = ap.parse_args()

    ref = None if args.reference == "@visible" else load_reference(args.reference)
    start = time.monotonic()
    polls = 0
    metric = None
    status = "timeout"
    while True:
        if args.source_ppm:
            frame = thumbnail(Image.open(args.source_ppm))
        else:
            try:
                frame = grab_root()
            except (subprocess.SubprocessError, OSError):
                frame = None
        polls += 1
        if frame is not None:
            metric, ok = measure(frame, ref)
            if ok:
                status = "matched"
                break
        if args.source_ppm or time.monotonic() - start >= args.timeout:
            break
        time.sleep(POLL_S)
    elapsed = time.monotonic() - start
    shown = "none" if metric is None else f"{metric:.2f}"
    with open(args.log, "a", encoding="utf-8") as log:
        log.write(f"{args.label} ref={args.reference.rsplit('/', 1)[-1]} {status} "
                  f"polls={polls} elapsed={elapsed:.1f} metric={shown}\n")
    if args.source_ppm:
        print(f"{status} metric={shown}")
    return 0 if status == "matched" else 1


if __name__ == "__main__":
    sys.exit(main())
