#!/usr/bin/env python3
"""MCR-17 regression check: Fun projectile meshes at every Car Graphics level.

Runs the native Missile fixture (``mcr-fun-frontend-smoke.py --missile-fixture``)
once per level in a private Xvfb display and reads the QA draw counts the
race logs at each evidence tick. Every in-flight missile must be drawn as its
DAT 357 mesh with its ground shadow; the 3x3 marker fallback fails the check.
Exits 77 when the canonical DAT, the font or ``xvfb-run`` is missing.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SMOKE = ROOT / "analysis/scripts/mcr-fun-frontend-smoke.py"
TICKS = (400, 404, 408, 412)
DRAWS = re.compile(r"qa_projectile_draws race=\d+ tick=(\d+) meshes=(\d+) shadows=(\d+) markers=(\d+)")
# Display and driver variables that could reach the owner's desktop.
UNSET = ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "SDL_VIDEODRIVER", "SDL_VIDEO_DRIVER")


def run_level(args, level: int, out: Path) -> dict:
    env = {k: v for k, v in os.environ.items() if k not in UNSET}
    env.update(MCR_QA_CAR_GRAPHICS=str(level), MCR_QA_FUN_MISSILE_MATCH="1",
               MCR_QA_FUN_CAPTURE_STATE="1",
               MCR_QA_EVIDENCE_TICKS=",".join(str(t) for t in TICKS))
    command = [args.xvfb_run, "-a", sys.executable, str(SMOKE), "--mode", "capture",
               "--missile-fixture", "--track-count", "1", "--exe", str(args.exe),
               "--dat", str(args.dat), "--font8", str(args.font8),
               "--capture-output", str(out), "--timeout", str(args.timeout)]
    result = subprocess.run(command, env=env, cwd=ROOT, capture_output=True, text=True,
                            timeout=args.timeout + 120)
    if result.returncode:
        raise RuntimeError(f"level {level}: fixture failed ({result.returncode})\n"
                           + "\n".join((result.stdout + result.stderr).splitlines()[-20:]))
    logs = "".join(p.read_text(errors="replace") for p in out.glob("*session.log"))
    draws = {int(m[1]): tuple(int(v) for v in m.groups()[1:]) for m in DRAWS.finditer(logs)}
    missing = [t for t in TICKS if t not in draws]
    if missing:
        raise RuntimeError(f"level {level}: no draw counts logged at ticks {missing}")
    failures = {t: d for t, d in draws.items() if t in TICKS and (d[0] < 1 or d[1] < 1 or d[2])}
    return {"level": level, "draws": {t: dict(zip(("meshes", "shadows", "markers"), draws[t]))
                                      for t in TICKS}, "failures": sorted(failures)}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, default=ROOT / "build/dev/mini-car-racing")
    parser.add_argument("--dat", type=Path, default=ROOT / "extracted/asphalt-duell/datfile.dat")
    parser.add_argument("--font8", type=Path,
                        default=ROOT / "extracted/asphalt-duell/resources/GDATA_CGSYSTEMFONT8.bin")
    parser.add_argument("--xvfb-run", default=shutil.which("xvfb-run") or "")
    parser.add_argument("--levels", default="0,1,2")
    parser.add_argument("--timeout", type=int, default=240)
    parser.add_argument("--keep", type=Path, help="keep the captures in this ignored directory")
    args = parser.parse_args()
    if not args.dat.is_file() or not args.font8.is_file() or not args.xvfb_run:
        print("SKIP: canonical DAT, system font or xvfb-run unavailable")
        return 77
    if not args.exe.is_file():
        print(f"FAIL: missing executable {args.exe}")
        return 1
    reports = []
    with tempfile.TemporaryDirectory(prefix="mcr17-projectile-") as temp:
        base = args.keep or Path(temp)
        for level in (int(v) for v in args.levels.split(",")):
            out = base / f"car-graphics-{level}"
            if out.exists():
                shutil.rmtree(out)
            reports.append(run_level(args, level, out))
    print(json.dumps(reports, indent=1))
    failed = [r["level"] for r in reports if r["failures"]]
    if failed:
        print(f"FAIL: projectile mesh or shadow missing, or marker drawn, at levels {failed}")
        return 1
    print("PASS: every evidence tick drew the missile mesh and shadow at each level")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
