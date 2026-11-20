#!/usr/bin/env python3
"""Compare retained original seed captures with the native Time Trial start.

Reads every analysis/raw/mcr10-start-grid/{matrix,seed}-c<N>-m<R> capture (the
ignored raw GDB log and manifest written by capture_mcr10_start_state.py),
runs the native viewer for the same course/model, and checks that the original
post-FUN_0040d440 pose, half-extent (+0x80c), selected course ID and camera
raster origin agree. Requires build/dev/mcr_race_viewer, xvfb-run and local
captures; it is an offline analysis aid, not part of ctest.
"""
import glob
import json
import math
import os
import re
import signal
import subprocess
import tempfile
import time

REPO = os.path.abspath(
    os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
)
VIEWER = os.path.join(REPO, "build/dev/mcr_race_viewer")


def run_native_fast(course: int, model: int, ppm_path: str) -> str:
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
        ppm_path,
    ]
    proc = subprocess.Popen(
        cmd,
        cwd=REPO,
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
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
        out, _ = proc.communicate(timeout=5.0)
    except subprocess.TimeoutExpired:
        os.killpg(proc.pid, signal.SIGKILL)
        out, _ = proc.communicate()
    return out


def main() -> int:
    if not os.path.isfile(VIEWER):
        raise SystemExit("build the dev preset first: build/dev/mcr_race_viewer missing")
    S = tempfile.mkdtemp(prefix="mcr10-matrix-native-")
    rows = []
    dirs = sorted(glob.glob(REPO + "/analysis/raw/mcr10-start-grid/matrix/c*-m*"))
    dirs += [
        d
        for d in sorted(
            glob.glob(REPO + "/analysis/raw/mcr10-start-grid/seed-c*-m*")
        )
        if re.search(r"seed-c(\d+)-m(\d)$", d)
    ]
    seen = set()
    for d in dirs:
        m = re.search(r"c(\d+)-m(\d)$", d)
        c, r = int(m.group(1)), int(m.group(2))
        if (c, r) in seen:
            continue
        js = glob.glob(d + "/mcr10-start-course-*-model-%d.json" % r)
        gl = glob.glob(d + "/*seed-boundary-gdb.log")
        if not js or not gl:
            continue
        man = json.load(open(js[0]))
        log = open(gl[0], errors="replace").read()
        mp = re.search(
            r"MCR10_POST_MODEL_CORRECTION row=\d+ driver=\S+ xyz=\(([^,]+),([^,]+),([^)]+)\) yaw=(\S+) extent_80c=(\S+)",
            log,
        )
        if not mp:
            continue
        ox, oy, oz, oyaw, oext = map(float, mp.groups())
        part = man["first_observed_active_sample"]["participants"][0]
        org = part["camera_raster_origin_xy"]
        sel = man["first_observed_active_sample"].get("selected_course_id")
        seen.add((c, r))
        rows.append(
            dict(
                course=c,
                row=r,
                sel=sel,
                orig=(ox, oy, oz, oyaw, oext),
                origin=org,
            )
        )
    rows.sort(key=lambda x: x["course"])
    out = []
    for x in rows:
        c, r = x["course"], x["row"]
        f = f"{S}/mat_n{c}.txt"
        ppm_path = f"{S}/mat_n{c}.ppm"
        if not os.path.exists(f) or os.path.getsize(f) == 0:
            txt = run_native_fast(c, r, ppm_path)
            with open(f, "w") as fh:
                fh.write(txt)
        t = open(f, errors="replace").read()
        mp = re.search(
            r"drive_start=.*?position=([^,]+),([^,]+),([^ ]+) yaw=(\S+) model_half_extent=(\S+)",
            t,
        )
        mo = re.search(r"drive_camera=origin=(-?\d+),(-?\d+)", t)
        if not mp or not mo:
            os.remove(f)  # never cache an empty or truncated native capture
            out.append((c, r, "NATIVE-MISSING"))
            continue
        nx, ny, nz, nyaw, next_ = map(float, mp.groups())
        dpos = max(
            abs(nx - x["orig"][0]),
            abs(ny - x["orig"][1]),
            abs(nz - x["orig"][2]),
        )
        dyaw = abs(((nyaw - x["orig"][3] + math.pi) % (2 * math.pi)) - math.pi)
        dext = abs(next_ - x["orig"][4])
        cam = (int(mo.group(1)), int(mo.group(2))) == tuple(x["origin"])
        ok = dpos < 2e-8 and dyaw < 2e-8 and dext < 2e-9 and cam and x["sel"] == c
        out.append(
            (
                c,
                r,
                "PASS" if ok else "FAIL",
                f"dpos={dpos:.2e} dyaw={dyaw:.2e} dext={dext:.2e} cam={'ok' if cam else 'MISMATCH'} orig_origin={x['origin']} sel={x['sel']}",
            )
        )
    for o in out:
        print(*o)
    passed = sum(1 for o in out if o[2] == "PASS")
    print(len(out), "cases;", passed, "PASS")
    print("native frames kept in", S)
    return 0 if len(out) == 35 and passed == 35 else 1


if __name__ == "__main__":
    raise SystemExit(main())
