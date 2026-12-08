#!/usr/bin/env python3
"""Build readiness-gate references from a calibration run (MCR-13 round 11).

A calibration run is a purchase-runner run started with `--capture-screens`: the runner
takes one root-window capture one second before each route click (picker-<s>s.ppm in its
evidence directory). Each capture is the screen the click expects (the screen before it,
named by fun_duel_run.plan_route). This tool reduces each capture to the 128x96 grayscale
thumbnail that mcr03-gate-wait.py compares against, and writes one file per screen name:

  analysis/raw/qa-harness/gate-refs/<NAME>/<screen>.bin   (12288 raw bytes)
  analysis/raw/qa-harness/gate-refs/<NAME>/index.json      (screen -> capture, time, mean)

The references are derived from captures, so they stay in the ignored analysis/raw tree.
The same references serve every route that shares the screen names (route variants).

Usage:
  fun_gate_refs.py --calib NAME [--refs NAME]
  fun_gate_refs.py --calib NAME --source-manifest PATH   (read a manifest outside the tree)
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

from PIL import Image, ImageStat

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
RUN_ROOT = ROOT / "analysis/raw/qa-harness"
REF_ROOT = RUN_ROOT / "gate-refs"
W, H = 128, 96


def thumbnail(path: Path) -> Image.Image:
    return Image.open(path).convert("L").resize((W, H), Image.BILINEAR)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--calib", required=True, help="calibration run name (analysis/raw/qa-harness/NAME)")
    ap.add_argument("--refs", default=None, help="output name (default: the calibration name)")
    ap.add_argument("--source-manifest", default=None, help="manifest path, if not the run directory")
    args = ap.parse_args()

    manifest_path = Path(args.source_manifest) if args.source_manifest else RUN_ROOT / args.calib / "manifest.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    steps = manifest.get("gate", {}).get("steps") or []
    evidence = manifest.get("evidence_dir")
    if not steps or not evidence:
        raise SystemExit("manifest has no gate steps or evidence directory: rerun the calibration "
                         "with --capture-screens")
    evidence_dir = Path(evidence)
    out_dir = REF_ROOT / (args.refs or args.calib)
    out_dir.mkdir(parents=True, exist_ok=True)

    index: dict[str, dict] = {}
    missing = []
    for step in steps:
        name = step["screen"]
        if name == "@visible":
            continue
        if name in index:
            continue  # first occurrence of a screen name is the reference
        capture = evidence_dir / f"picker-{int(step['time']) - 1}s.ppm"
        if not capture.is_file():
            missing.append({"screen": name, "capture": capture.name})
            continue
        thumb = thumbnail(capture)
        (out_dir / f"{name}.bin").write_bytes(thumb.tobytes())
        index[name] = {"capture": capture.name, "click_time": step["time"],
                       "mean_luma": round(ImageStat.Stat(thumb).mean[0], 2)}
    (out_dir / "index.json").write_text(json.dumps({
        "calibration_run": manifest.get("run"), "evidence_dir": str(evidence_dir),
        "size": [W, H], "references": index, "missing_captures": missing}, indent=2) + "\n",
        encoding="utf-8")
    print(f"wrote {len(index)} references to {out_dir}")
    for name in sorted(index, key=lambda n: index[n]["click_time"]):
        print(f"  {index[name]['click_time']:>4}s {name:24s} mean {index[name]['mean_luma']}")
    if missing:
        print(f"missing captures: {missing}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
