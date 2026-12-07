#!/usr/bin/env python3
"""Prepared-pose projectile run on the isolated Wine runner (MCR-13 QA aid).

The PE32 shim places the car at a fixed pose before the original update at
POSE_TICK, prepares front slot 1 with one round, and holds the scripted front-1
key from FIRE_TICK. The original trigger, FUN_00411390 and the projectile
manager then run unchanged. The shim writes per-tick car and projectile state
(fun_proj_state.bin) and edge-call rows (fun_proj_edge_calls.bin).

This is a PREPARED run: the pose and loadout are written by the shim, not reached
by driving. Label every result accordingly. Outputs stay under the ignored
analysis/raw/qa-harness/<name>/ directory.

Usage:
  fun_prepared_pose_run.py --world 42 --weapon 2 --name RUN_DIR [--end-tick 1100]
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT))
from analysis.qa_harness.fun_ctf_route_driver import route_clicks  # noqa: E402

RUN_ROOT = ROOT / "analysis/raw/qa-harness"
SHIM_DLL = ROOT / "analysis/raw/qa-harness/bin/dinput.dll"
RUNNER = ROOT / "analysis/scripts/run-mcr03-wine.sh"
MICRO = 1_000_000
# Default MCR-13 world-42 pose: lane between the walls at y=1.922 and y=3.422,
# on the flat approach (z=0) east of the ramp. Yaw 0.4 rad aims the shot at the
# y=3.422 wall near x about 5.2, on the ramp (ground z about 0.10).
DEFAULT_POSE_UM = (4_200_000, 3_000_000, 0, 400_000, 921_061, 389_418)
WEAPON_IDS = {2, 3, 7}
FRONT1_MASK = 0x40


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def pose_text(values: tuple[int, ...]) -> str:
    return ",".join(str(int(v)) for v in values)


def pose_check(values: tuple[int, ...]) -> None:
    x, y, z, yaw, fx, fy = (v / MICRO for v in values)
    if abs(math.hypot(fx, fy) - 1.0) > 2e-6:
        raise SystemExit("forward vector must be unit length within 2e-6")
    if abs(fx - math.cos(yaw)) > 2e-6 or abs(fy - math.sin(yaw)) > 2e-6:
        raise SystemExit("forward vector must equal (cos yaw, sin yaw) within 2e-6")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--world", type=int, default=42)
    ap.add_argument("--weapon", type=int, required=True, choices=sorted(WEAPON_IDS))
    ap.add_argument("--name", required=True)
    ap.add_argument("--pose-tick", type=int, default=499)
    ap.add_argument("--fire-tick", type=int, default=500)
    ap.add_argument("--fire-hold-until", type=int, default=620)
    ap.add_argument("--end-tick", type=int, default=1100)
    ap.add_argument("--pose-um", default=pose_text(DEFAULT_POSE_UM),
                    help="x,y,z,yaw(urad),fx,fy in micro-units")
    ap.add_argument("--iso", default="/mnt/asphalt")
    ap.add_argument("--timeout", default="900")
    args = ap.parse_args()

    values = tuple(int(v) for v in args.pose_um.split(","))
    if len(values) != 6:
        raise SystemExit("--pose-um needs six values")
    pose_check(values)
    if not SHIM_DLL.is_file():
        raise SystemExit("build the shim first: python3 analysis/qa_harness/build_shim.py")
    if not (args.fire_tick > args.pose_tick and args.end_tick > args.fire_tick):
        raise SystemExit("require pose_tick < fire_tick < end_tick")

    session = RUN_ROOT / args.name
    if session.exists():
        raise SystemExit(f"refusing to reuse existing run dir {session}")
    qa_io = session / "qa-io"
    qa_io.mkdir(parents=True)
    config = session / "config.txt"
    config.write_text(
        "\n".join([
            "MODE=batch",
            "FUN_TRACE=1",
            "ALLOW_FALSE_START=1",
            "EXIT_ON_DONE=1",
            f"MAX_SIM_TICKS={args.end_tick + 10}",
            "MAX_TOTAL_STEPS=3000",
            "RENDER_STRIDE=1000000",
            "CAPTURE_EVERY=0",
            f"FUN_PREPARE_POSE_TICK={args.pose_tick}",
            f"FUN_PREPARE_POSE={pose_text(values)}",
            f"FUN_PREPARE_POSE_WEAPON={args.weapon}",
            f"FUN_PROJ_STATE_FROM={args.pose_tick}",
            f"FUN_PROJ_STATE_TRACE={args.end_tick}",
            f"KEY={args.fire_tick}:{args.fire_hold_until}:0x{FRONT1_MASK:02x}",
            "",
        ]),
        encoding="ascii",
    )

    clicks = route_clicks(args.world, "ctf")
    last_click = max(int(clicks[i + 1]) for i in range(0, len(clicks), 4))
    env = {k: v for k, v in os.environ.items()
           if k not in ("DISPLAY", "WAYLAND_DISPLAY", "SDL_VIDEODRIVER", "SDL_AUDIODRIVER")}
    env["MCR03_TIMEOUT_SECONDS"] = args.timeout
    env["MCR03_CAPTURE_SCREEN"] = "1"  # the runner requires it for --click-after input
    env["MCR03_CAPTURE_DELAY_SECONDS"] = str(last_click + 10)
    cmd = ["bash", str(RUNNER), "--qa-shim-config", str(config), "--qa-io-dir", str(qa_io),
           *clicks, args.iso]
    with (session / "runner_stdout.log").open("w", encoding="utf-8") as out, \
            (session / "runner_stderr.log").open("w", encoding="utf-8") as err:
        proc = subprocess.run(cmd, cwd=ROOT, env=env, stdout=out, stderr=err, check=False)

    shim_log = (qa_io / "shim.log").read_text(encoding="ascii", errors="replace") \
        if (qa_io / "shim.log").is_file() else ""
    manifest = {
        "run": args.name,
        "world": args.world,
        "weapon_id": args.weapon,
        "pose_tick": args.pose_tick,
        "fire_tick": args.fire_tick,
        "fire_hold_until": args.fire_hold_until,
        "end_tick": args.end_tick,
        "pose_um_x_y_z_yaw_fx_fy": list(values),
        "runner_exit": proc.returncode,
        "shim_sha256": sha256(SHIM_DLL),
        "pose_applied": "FUN_PREPARE_POSE applied" in shim_log,
        "shim_log_lines": [line for line in shim_log.splitlines() if "FUN_PREPARE" in line
                           or "verified QA hooks" in line or "error" in line.lower()][:20],
        "outputs": {},
    }
    for name in ("fun_proj_state.bin", "fun_proj_edge_calls.bin", "telemetry.bin", "fun_state.bin"):
        path = qa_io / name
        if path.is_file():
            manifest["outputs"][name] = {"bytes": path.stat().st_size, "sha256": sha256(path)}
    (session / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({k: manifest[k] for k in ("run", "runner_exit", "pose_applied")}))
    return proc.returncode


if __name__ == "__main__":
    raise SystemExit(main())
