#!/usr/bin/env python3
"""Compare retained original B1 projected body+wheel captures against native --drive.

Reads every analysis/raw/mcr10-start-grid/body-c<N>-m<R>/*gdb.log capture
(FUN_00413700 return at VA 0x424278), launches the native viewer with
MCR10_DUMP_PROJECTION=1 in headless Xvfb, and verifies projected bounds and
per-vertex (x_16_16, y) coordinates against the original capture.

Offline aid: requires local raw captures and a built build/dev/mcr_race_viewer.
"""
from __future__ import annotations

import glob
import os
import re
import signal
import struct
import subprocess
import sys
import tempfile
import time

REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
RAW = os.path.join(REPO, "analysis", "raw", "mcr10-start-grid")
VIEWER = os.path.join(REPO, "build", "dev", "mcr_race_viewer")


def parse_i32(word: int) -> int:
    return struct.unpack("<i", struct.pack("<I", word & 0xFFFFFFFF))[0]


def parse_i16(word: int) -> int:
    return struct.unpack("<h", struct.pack("<H", word & 0xFFFF))[0]


def parse_gdb_capture(log_path: str):
    text = open(log_path, errors="replace").read()
    m_b1 = re.search(
        r"^MCR10_BODY_B1 hit=1 visible=(\d+) .*?bounds=([^\s]+) screen=([^\s]+) count=(\d+)",
        text,
        re.M,
    )
    m_verts = re.search(
        r"^MCR10_BODY_VERTICES count=(\d+)\n(.*?)^MCR10_BODY_END hit=1",
        text,
        re.M | re.S,
    )
    if not m_b1 or not m_verts:
        return None
    visible = int(m_b1.group(1))
    orig_bounds = tuple(int(v) for v in m_b1.group(2).split(","))
    orig_count = int(m_b1.group(4))
    words: list[int] = []
    for line in m_verts.group(2).strip().splitlines():
        if ":" not in line:
            continue
        rhs = line.split(":", 1)[1]
        for token in rhs.split():
            words.append(int(token, 16))
    recs = []
    for i in range(len(words) // 7):
        base = i * 7
        x_16_16 = parse_i32(words[base + 3])
        z_16_16 = parse_i32(words[base + 5])
        y = parse_i16(words[base + 6])
        recs.append((x_16_16, y, z_16_16))
    return {
        "visible": visible,
        "bounds": orig_bounds,
        "count": orig_count,
        "records": recs[:orig_count],
    }


def run_native_projection(course: int, model: int, ppm_path: str):
    env = os.environ.copy()
    env["MCR10_DUMP_PROJECTION"] = "1"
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
        ppm_path,
    ]
    proc = subprocess.Popen(
        cmd,
        cwd=REPO,
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        start_new_session=True,
    )
    deadline = time.monotonic() + 20.0
    while time.monotonic() < deadline:
        if os.path.isfile(ppm_path) and os.path.getsize(ppm_path) >= 640 * 460 * 3:
            time.sleep(0.1)
            break
        if proc.poll() is not None:
            break
        time.sleep(0.1)
    if proc.poll() is None:
        os.killpg(proc.pid, signal.SIGINT)
    try:
        stdout, stderr = proc.communicate(timeout=5.0)
    except subprocess.TimeoutExpired:
        os.killpg(proc.pid, signal.SIGKILL)
        stdout, stderr = proc.communicate()

    m_proj = re.search(
        r"^native_projection bounds=(-?\d+),(-?\d+),(-?\d+),(-?\d+) vertices=(\d+)",
        stderr,
        re.M,
    )
    if not m_proj:
        raise RuntimeError(f"native projection dump missing for c{course}-m{model}:\n{stderr}")
    nat_bounds = tuple(int(m_proj.group(i)) for i in range(1, 5))
    nat_count = int(m_proj.group(5))
    verts = {}
    for m_v in re.finditer(
        r"^nv (\d+) (-?\d+) (-?\d+) (-?\d+)$", stderr, re.M
    ):
        verts[int(m_v.group(1))] = (
            int(m_v.group(2)),
            int(m_v.group(3)),
            int(m_v.group(4)),
        )
    nat_records = [verts[i] for i in range(nat_count)]
    return nat_bounds, nat_records, stdout


def main() -> int:
    if not os.path.isfile(VIEWER):
        sys.exit("build the dev preset first: build/dev/mcr_race_viewer missing")
    dirs = sorted(glob.glob(os.path.join(RAW, "body-c*-m*")))
    if not dirs:
        sys.exit(f"no body-c*-m* captures found under {RAW}")

    failures = 0
    compared_dirs = 0
    with tempfile.TemporaryDirectory(prefix="mcr10-body-cmp-") as tmp:
        for d in dirs:
            m = re.search(r"body-c(\d+)-m(\d)$", d)
            if not m:
                continue
            course, model = int(m.group(1)), int(m.group(2))
            logs = sorted(glob.glob(os.path.join(d, "*gdb.log")))
            if not logs:
                print(f"c{course:02d} m{model}: FAIL (missing gdb log)")
                failures += 1
                continue
            orig = parse_gdb_capture(logs[-1])
            if orig is None:
                print(f"c{course:02d} m{model}: FAIL (missing MCR10_BODY_B1/VERTICES)")
                failures += 1
                continue
            ppm_path = os.path.join(tmp, f"c{course:02d}_m{model}.ppm")
            nat_bounds, nat_records, _ = run_native_projection(course, model, ppm_path)
            if len(nat_records) != orig["count"]:
                print(
                    f"c{course:02d} m{model}: FAIL (vertex count nat={len(nat_records)} orig={orig['count']})"
                )
                failures += 1
                continue

            compared = min(len(orig["records"]), len(nat_records))
            dxs = [
                (nat_records[i][0] - orig["records"][i][0]) / 65536.0
                for i in range(compared)
            ]
            dys = [nat_records[i][1] - orig["records"][i][1] for i in range(compared)]
            max_abs_dx = max(abs(x) for x in dxs)
            mean_dx = sum(dxs) / len(dxs)
            min_dy = min(dys)
            max_dy = max(dys)
            bounds_ok = nat_bounds == orig["bounds"]
            ok = bounds_ok and max_abs_dx < 0.02 and min_dy == 0 and max_dy == 0
            status = "PASS" if ok else "FAIL"
            if not ok:
                failures += 1
            compared_dirs += 1
            bounds_str = "eq" if bounds_ok else f"{nat_bounds}!={orig['bounds']}"
            print(
                f"c{course:02d} m{model}: {status} compared={compared}/{orig['count']} "
                f"bounds={bounds_str} "
                f"mean_dx={mean_dx:+.3f} max_abs_dx={max_abs_dx:.3f}px dy=[{min_dy},{max_dy}]"
            )

    print(f"summary: {compared_dirs} captures, {failures} failures")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
