#!/usr/bin/env python3
"""Compare full post-HUD original frames against the native Time Trial frame.

The original full frames come from ``mcr_qa_harness.py capture-original``
(``qa-io/frames_full`` / ``frames_full``).  The native frame is rendered by
``mcr_race_viewer --drive --time-trial --size 640 480`` from the retained
original replay, with exact-tick trimmed replays.

Usage:
  python3 analysis/scripts/compare_mcr111_hud_frames.py \
      --original-run analysis/raw/qa-harness/hud-countdown-full \
      --out-dir /tmp/opencode/hud-compare --ticks 0,120,240,360
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image

REPO_ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO_ROOT / "analysis"))

from qa_harness.native_adapter import run_native_replay  # noqa: E402

REGIONS = {
    "full": (0, 0, 640, 480),
    "hud_top_left": (0, 0, 160, 160),
    "hud_lap": (0, 0, 80, 44),
    "hud_minimap": (0, 40, 130, 110),
    "hud_times": (470, 0, 640, 62),
    "status_strip": (0, 460, 640, 480),
    "status_health": (150, 455, 220, 480),
    "background": (170, 110, 470, 440),
    # Goal-specific presentation ROIs are intentionally broad enough to cover
    # the full moving wreckage and the arrow's fitted anchor over the sampled
    # transitions. They are reported alongside full-frame and HUD regions.
    "destruction_effect": (245, 145, 405, 305),
    "destruction_fireball": (275, 180, 375, 275),
    "destruction_debris_above": (270, 145, 405, 205),
    "destruction_debris_right": (340, 170, 405, 280),
    "hidden_vehicle_arrow": (270, 195, 390, 250),
}


def _load_rgb(path: Path) -> np.ndarray:
    with Image.open(path) as image:
        return np.asarray(image.convert("RGB")).astype(np.int16)


def _region_metrics(original: np.ndarray, native: np.ndarray, box) -> dict:
    x0, y0, x1, y1 = box
    a = original[y0:y1, x0:x1]
    b = native[y0:y1, x0:x1]
    diff = np.abs(a - b)
    return {
        "mae": round(float(diff.mean()), 4),
        "max_abs": int(diff.max()),
        "exact_fraction": round(float(np.all(diff == 0, axis=2).mean()), 5),
        "pixels_gt8": round(float(np.any(diff > 8, axis=2).mean()), 5),
    }


def _write_triptych(original: np.ndarray, native: np.ndarray, path: Path) -> None:
    diff = np.clip(np.abs(original - native) * 4, 0, 255).astype(np.uint8)
    top = np.concatenate([original.astype(np.uint8), native.astype(np.uint8)], axis=0)
    strip = np.full((6, 640, 3), 255, dtype=np.uint8)
    image = Image.fromarray(np.concatenate([top, strip, diff], axis=0))
    image.save(path)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--original-run", required=True, type=Path)
    parser.add_argument("--out-dir", required=True, type=Path)
    parser.add_argument("--ticks", default="")
    parser.add_argument("--viewer-path", type=Path,
                        help="Native viewer executable (defaults to the dev preset)")
    parser.add_argument("--course", type=int, default=0)
    parser.add_argument("--model", type=int, default=2)
    parser.add_argument("--variant", type=int, default=8)
    parser.add_argument("--best-time-centis", type=int, default=3975)
    parser.add_argument("--start-stage", type=int, default=0,
                        help="Countdown stage of the original trace's first record "
                             "(0 for allow_false_start runs, 3 for green-start traces)")
    parser.add_argument("--max-ticks", type=int, default=8)
    parser.add_argument("--no-triptychs", action="store_true",
                        help="Compute frame metrics without writing 3x-size triptychs")
    args = parser.parse_args()

    run_dir = args.original_run.resolve()
    frames_dir = run_dir / "frames_full"
    if not frames_dir.is_dir():
        frames_dir = run_dir / "qa-io" / "frames_full"
    if not frames_dir.is_dir():
        raise SystemExit(f"full frames not found under {run_dir}")
    manifest = json.loads((run_dir / "manifest.json").read_text(encoding="utf-8"))
    replay = run_dir / "original_replay.mcrtrace"
    if not replay.is_file():
        raise SystemExit(f"original replay not found: {replay}")

    available = sorted({
        int(path.stem.rsplit("_", 1)[1])
        for pattern in ("frame_full_*.ppm", "frame_full_*.png")
        for path in frames_dir.glob(pattern)
    })
    if args.ticks:
        ticks = [int(t) for t in args.ticks.split(",") if t.strip()]
    else:
        ticks = available[: args.max_ticks]
    ticks = [t for t in ticks if t in available]
    if not ticks:
        raise SystemExit("no requested ticks are present in the original run")

    out_dir = args.out_dir.resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    native_ticks = [t + 1 for t in ticks]
    extra = [
        "--time-trial",
        "--time-trial-laps",
        "1",
        "--best-time-centis",
        str(args.best_time_centis),
    ]
    if args.start_stage:
        if args.start_stage < 0 or args.start_stage > 3:
            raise SystemExit("--start-stage must be 0..3")
        extra.extend(["--time-trial-start-stage", str(args.start_stage)])
    result = run_native_replay(
        replay,
        out_dir / "native",
        course=args.course,
        model=args.model,
        variant=args.variant,
        capture_ticks=native_ticks,
        viewer_path=args.viewer_path,
        viewer_size=(640, 480),
        extra_viewer_args=extra,
    )

    frames = []
    triptych_dir = out_dir / "triptychs"
    if not args.no_triptychs:
        triptych_dir.mkdir(exist_ok=True)
    for original_tick in ticks:
        original_ppm = frames_dir / f"frame_full_{original_tick:06d}.ppm"
        if not original_ppm.is_file():
            original_ppm = frames_dir / f"frame_full_{original_tick:06d}.png"
        native_ppm = result.captures.get(original_tick + 1)
        if native_ppm is None or not Path(native_ppm).is_file():
            raise SystemExit(f"native capture missing for tick {original_tick + 1}")
        original = _load_rgb(original_ppm)
        native = _load_rgb(Path(native_ppm))
        if original.shape != native.shape:
            raise SystemExit(
                f"frame size mismatch at tick {original_tick}: "
                f"{original.shape} vs {native.shape}"
            )
        regions = {
            name: _region_metrics(original, native, box)
            for name, box in REGIONS.items()
        }
        if not args.no_triptychs:
            _write_triptych(original, native,
                            triptych_dir / f"triptych_{original_tick:06d}.png")
        frames.append({
            "original_tick": original_tick,
            "native_tick": original_tick + 1,
            "regions": regions,
        })
        print(
            f"tick {original_tick:4d}: full MAE {regions['full']['mae']:.3f}  "
            f"hud MAE {regions['hud_top_left']['mae']:.3f}  "
            f"strip MAE {regions['status_strip']['mae']:.3f}  "
            f"bg MAE {regions['background']['mae']:.3f}"
        )

    report = {
        "original_run": str(run_dir),
        "scenario": manifest.get("scenario"),
        "course": args.course,
        "model": args.model,
        "variant": args.variant,
        "viewer_path": str(args.viewer_path.resolve())
            if args.viewer_path is not None else None,
        "best_time_centis": args.best_time_centis,
        "native_mode": result.mode,
        "frames": frames,
    }
    (out_dir / "hud_compare.json").write_text(
        json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"report: {out_dir / 'hud_compare.json'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
