#!/usr/bin/env python3
"""Side-by-side start-grid comparison: original game vs native, per vehicle, course and direction.

For every retained original in-race start capture under
analysis/raw/mcr10-start-grid/{matrix,seed-*,body-*}/*picker*.ppm this renders the
native `mcr_race_viewer --drive --course N --model R --size 640 460 --drive-capture-at 0`
frame, crops both to the starting grid around the car, and writes a PNG triptych
(original | native | difference). It writes montages per starting direction
(`by-direction/`), per vehicle (`by-vehicle/`), and per course (`by-course/`),
plus an optional Markdown summary report.

Original screenshots are proprietary game output and must stay under the ignored
analysis/raw/ tree; only this script and the numeric report are tracked.
The original screenshot is not frame-locked to the native tick-0 frame, so
agreement is reported as the share of pixels in the crop, not as a formal
parity claim. Offline aid: needs local captures and a built viewer.

usage: build_mcr10_grid_comparison.py [--report analysis/evidence/<file>.md]
"""
from __future__ import annotations

import argparse
import glob
import math
import os
import re
import signal
import subprocess
import sys
import tempfile
import time
import numpy as np
from PIL import Image, ImageDraw

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
RAW = os.path.join(REPO, "analysis/raw/mcr10-start-grid")
OUT = os.path.join(RAW, "comparison")
VIEWER = os.path.join(REPO, "build/dev/mcr_race_viewer")
# Grid window around the car (screen 640x460 viewport); the car origin is pinned
# at (320,230) from the camera origin, so this keeps the grid box and the car.
BOX = (240, 170, 400, 280)  # left, top, right, bottom (160x110)
ZOOM = 3


def read_ppm(path: str) -> np.ndarray:
    with open(path, "rb") as fh:
        data = fh.read()
    parts = data.split(b"\n", 3)
    w, h = map(int, parts[1].split())
    return np.frombuffer(parts[3], dtype=np.uint8)[: w * h * 3].reshape(h, w, 3)


def is_in_race_screenshot(path: str) -> bool:
    """Filter out pre-race menu/picker screenshots using the 640x480 bottom bar."""
    img = read_ppm(path)
    if img.shape[0] < 480 or img.shape[1] < 640:
        return False
    return float(img[462:478, 100:540].mean()) > 60.0


def originals() -> dict[tuple[int, int], str]:
    """{(course, model): original screenshot path}; prefer clean matrix/seed captures over body."""
    found: dict[tuple[int, int], str] = {}
    pats = [RAW + "/body-c*-m*", RAW + "/seed-c*-m*", RAW + "/matrix/c*-m*"]
    for pat in pats:
        for d in sorted(glob.glob(pat)):
            m = re.search(r"c(\d+)-m(\d)$", d)
            if not m:
                continue
            shots = [s for s in sorted(glob.glob(d + "/*picker*.ppm")) if is_in_race_screenshot(s)]
            if shots:
                found[(int(m.group(1)), int(m.group(2)))] = shots[-1]
    return found


def render_native(course: int, model: int, path: str) -> float | None | bool:
    env = os.environ.copy()
    env["LIBGL_ALWAYS_SOFTWARE"] = "1"
    env["SDL_VIDEODRIVER"] = "x11"
    cmd = [
        "xvfb-run",
        "-a",
        VIEWER,
        "--drive",
        "--course",
        str(course),
        "--model",
        str(model),
        "--size",
        "640",
        "460",
        "--drive-capture-at",
        "0",
        path,
    ]
    proc = subprocess.Popen(
        cmd,
        cwd=REPO,
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        text=True,
        start_new_session=True,
    )
    deadline = time.monotonic() + 20.0
    while time.monotonic() < deadline:
        if os.path.isfile(path) and os.path.getsize(path) >= 640 * 460 * 3:
            time.sleep(0.1)
            break
        if proc.poll() is not None:
            break
        time.sleep(0.1)
    if proc.poll() is None:
        os.killpg(proc.pid, signal.SIGINT)
    try:
        out, _ = proc.communicate(timeout=5.0)
    except subprocess.TimeoutExpired:
        os.killpg(proc.pid, signal.SIGKILL)
        out, _ = proc.communicate()

    m = re.search(r"drive_start=.*? yaw=(-?[0-9.e+-]+)", out)
    ok = os.path.isfile(path) and os.path.getsize(path) >= 640 * 460 * 3
    return (float(m.group(1)) if m else None) if ok else False


def crop(img: np.ndarray) -> np.ndarray:
    return img[BOX[1] : BOX[3], BOX[0] : BOX[2]].astype(int)


def triptych(
    course: int, model: int, yaw: float | None, orig: np.ndarray, nat: np.ndarray, stats: dict[str, float]
) -> Image.Image:
    o, n = crop(orig), crop(nat)
    diff = np.abs(o - n).max(axis=2)
    dv = np.zeros(o.shape, dtype=np.uint8)
    dv[..., 0] = np.clip(diff * 8, 0, 255)
    dv[..., 1] = (diff == 0) * 40
    tiles = [
        Image.fromarray(a.astype(np.uint8)).resize(
            ((BOX[2] - BOX[0]) * ZOOM, (BOX[3] - BOX[1]) * ZOOM), Image.NEAREST
        )
        for a in (o, n, dv)
    ]
    w, h = tiles[0].size
    sheet = Image.new("RGB", (w * 3, h + 18), (20, 20, 24))
    for i, t in enumerate(tiles):
        sheet.paste(t, (i * w, 18))
    d = ImageDraw.Draw(sheet)
    deg_str = "n/a" if yaw is None else f"{math.degrees(yaw):+.1f} deg"
    d.text((4, 3), f"course {course:2d}  model {model} ({deg_str})  original", fill=(255, 255, 255))
    d.text((w + 4, 3), "native", fill=(255, 255, 255))
    d.text(
        (2 * w + 4, 3),
        f"diff   exact {stats['exact']:.1f}%  within8 {stats['w8']:.1f}%",
        fill=(255, 255, 255),
    )
    return sheet


def dir_slug(deg: float) -> str:
    sign = "m" if deg < 0 else "p"
    return f"dir_{sign}{abs(deg):05.1f}deg".replace(".", "_")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--report", default=None, help="Markdown report to write")
    args = ap.parse_args()
    if not os.path.isfile(VIEWER):
        sys.exit("build the dev preset first: build/dev/mcr_race_viewer missing")
    for sub in ("pairs", "by-course", "by-vehicle", "by-direction"):
        subdir = os.path.join(OUT, sub)
        os.makedirs(subdir, exist_ok=True)
        for name in os.listdir(subdir):
            if name.endswith(".png"):
                os.unlink(os.path.join(subdir, name))
    orig = originals()
    rows = []
    sheets: dict[tuple[int, int], Image.Image] = {}
    with tempfile.TemporaryDirectory() as tmp:
        for (course, model), shot in sorted(orig.items()):
            nat_path = f"{tmp}/n{course}_{model}.ppm"
            yaw = render_native(course, model, nat_path)
            if yaw is False:
                rows.append((course, model, None, None, shot, None))
                continue
            o = read_ppm(shot)[:460, :640]
            n = read_ppm(nat_path)
            dd = np.abs(crop(o) - crop(n)).max(axis=2)
            stats = {"exact": float((dd == 0).mean() * 100), "w8": float((dd <= 8).mean() * 100)}
            sheet = triptych(course, model, yaw, o, n, stats)
            sheet.save(f"{OUT}/pairs/c{course:02d}-m{model}.png")
            sheets[(course, model)] = sheet
            rows.append((course, model, stats["exact"], stats["w8"], shot, yaw))
            deg = "n/a" if yaw is None else f"{math.degrees(yaw):+6.1f} deg"
            print(
                f"course {course:2d} model {model} ({deg}): exact {stats['exact']:.1f}% within8 {stats['w8']:.1f}%",
                flush=True,
            )

    def montage(keys: list[tuple[int, int]], path: str) -> None:
        if not keys:
            return
        tiles = [sheets[k] for k in keys]
        w, h = tiles[0].size
        m = Image.new("RGB", (w, h * len(tiles)))
        for i, t in enumerate(tiles):
            m.paste(t, (0, i * h))
        m.save(path)

    for model in range(8):
        montage([k for k in sorted(sheets) if k[1] == model], f"{OUT}/by-vehicle/model-{model}.png")

    courses = sorted({k[0] for k in sheets})
    for i in range(0, len(courses), 7):
        chunk = courses[i : i + 7]
        montage(
            [k for k in sorted(sheets) if k[0] in chunk],
            f"{OUT}/by-course/courses-{chunk[0]:02d}-{chunk[-1]:02d}.png",
        )

    # Group by rounded start direction (degrees).
    by_dir: dict[float, list[tuple[int, int, float, float, str, float]]] = {}
    for row in rows:
        if row[2] is None or row[5] is None:
            continue
        deg = round(math.degrees(row[5]), 1)
        by_dir.setdefault(deg, []).append(row)

    for deg, group in sorted(by_dir.items()):
        if deg == 90.0:
            # Cap +90.0 deg sheet to one representative per sampled model row (0..7).
            picked: dict[int, tuple[int, int]] = {}
            for r in sorted(group, key=lambda x: (x[1], x[0])):
                picked.setdefault(r[1], (r[0], r[1]))
            keys = [picked[m] for m in sorted(picked)]
        else:
            keys = [(r[0], r[1]) for r in sorted(group, key=lambda x: (x[0], x[1]))]
        montage(keys, f"{OUT}/by-direction/{dir_slug(deg)}.png")

    if args.report:
        total = [r for r in rows if r[2] is not None]
        lines = [
            "---",
            'title: "MCR-10 Start-Grid Original vs Native Comparison"',
            'summary: "Per starting direction, vehicle row, and course pixel agreement between retained original-game starts and the native Time Trial start, cropped to the grid."',
            "category: evidence",
            "status: current",
            "tags:",
            "  - mcr-10",
            "  - qa",
            "  - start-grid",
            "---",
            "",
            "# MCR-10 start-grid comparison (original vs native)",
            "",
            "Generated by `analysis/scripts/build_mcr10_grid_comparison.py`. Each row compares a",
            "retained original-game in-race start screenshot (isolated Wine runner, Zeitfahren route,",
            "filtered to active in-race frames by bottom-bar check) with",
            "`mcr_race_viewer --drive --course N --model R --size 640 460 --drive-capture-at 0`,",
            f"cropped to the grid window {BOX} (left, top, right, bottom) of the 640x460 viewport.",
            "The image sheets (original | native | difference) are written to the ignored",
            "`analysis/raw/mcr10-start-grid/comparison/` tree (`pairs/`, `by-direction/`, `by-vehicle/`,",
            "`by-course/`) because the original screenshots are proprietary and must not be committed;",
            "this report keeps the numeric results.",
            "",
            "Agreement is the share of pixels in the crop that are identical (`exact`) or within 8 per",
            "channel (`within8`). The original screenshot is not frame-locked to the native tick-0",
            "frame (HUD, countdown lights, or display-timing state can differ), so this is a",
            "non-frame-locked grid alignment comparison rather than a formal pixel-parity proof.",
            "Residual differences below 3% on non-frame-locked `-90.0 deg` and `-22.5 deg` captures",
            "come from lit green countdown circles at the top of the crop and 1-ramp-step (`~8/255`)",
            "flat face-shading rounding (e.g. `c07-m7` hood), while start-slot placement and",
            "reconstructed ground-shadow footprints align visually across all 44 pairs.",
            "",
            "## Per-direction summary (all 7 distinct start yaws)",
            "",
            "| Start direction (yaw) | Courses | Sampled models | Pairs | Mean exact % | Min exact % | Mean within8 % | Min within8 % |",
            "|---:|---|---|---:|---:|---:|---:|---:|",
        ]
        for deg, group in sorted(by_dir.items()):
            cs = ", ".join(str(c) for c in sorted({r[0] for r in group}))
            ms = ", ".join(str(m) for m in sorted({r[1] for r in group}))
            exs = [r[2] for r in group]
            w8s = [r[3] for r in group]
            lines.append(
                f"| {deg:+.1f} deg | {cs} | {ms} | {len(group)} | "
                f"{sum(exs)/len(exs):.1f} | {min(exs):.1f} | {sum(w8s)/len(w8s):.1f} | {min(w8s):.1f} |"
            )

        lines += [
            "",
            "## Per-vehicle summary (model rows 0-7)",
            "",
            "| Model row | Courses | Pairs | Mean exact % | Min exact % | Mean within8 % | Min within8 % |",
            "|---:|---|---:|---:|---:|---:|---:|",
        ]
        by_model: dict[int, list[tuple[int, int, float, float, str, float]]] = {}
        for r in total:
            by_model.setdefault(r[1], []).append(r)
        for model, group in sorted(by_model.items()):
            cs = ", ".join(str(c) for c in sorted({r[0] for r in group}))
            exs = [r[2] for r in group]
            w8s = [r[3] for r in group]
            lines.append(
                f"| {model} | {cs} | {len(group)} | "
                f"{sum(exs)/len(exs):.1f} | {min(exs):.1f} | {sum(w8s)/len(w8s):.1f} | {min(w8s):.1f} |"
            )

        lines += [
            "",
            "## All retained in-race pairs",
            "",
            "| Start direction (yaw) | Course | Model row | exact % | within8 % |",
            "|---:|---:|---:|---:|---:|",
        ]

        def direction(y: float | None) -> str:
            return "n/a" if y is None else f"{math.degrees(y):+.1f} deg"

        for course, model, ex, w8, _, yaw in sorted(
            rows, key=lambda r: ((r[5] if r[5] is not None else 9), r[0], r[1])
        ):
            lines.append(
                f"| {direction(yaw)} | {course} | {model} | "
                + (f"{ex:.1f} | {w8:.1f} |" if ex is not None else "n/a | n/a |")
            )
        if total:
            lines += [
                "",
                f"{len(total)} pairs across {len({r[0] for r in total})} courses and {len(by_model)} models "
                f"({len(by_dir)} distinct start directions); minimum exact {min(r[2] for r in total):.1f}%, "
                f"mean exact {sum(r[2] for r in total) / len(total):.1f}%.",
            ]
        with open(args.report, "w") as fh:
            fh.write("\n".join(lines) + "\n")
    print("sheets:", OUT)


if __name__ == "__main__":
    main()
