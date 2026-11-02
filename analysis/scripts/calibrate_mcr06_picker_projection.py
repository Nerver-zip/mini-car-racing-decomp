#!/usr/bin/env python3
"""Fit one shared scale and translation to isolated picker silhouettes.

This is a comparative calibration diagnostic. It ranks the existing yaw-sweep
frames under one uniform 2D fit and does not recover or claim the game's native
projection, row placement, visibility, lighting, or rasterization.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
from dataclasses import dataclass, field
from pathlib import Path
from typing import Iterable

from PIL import Image

from score_mcr06_picker_silhouette import iou, parse_labeled_path, picker_mask, viewer_mask


ROW_BY_LABEL = {
    "Micro": 0,
    "Kleinwagen": 1,
    "Straßenkreuzer": 2,
    "Kleinlaster": 3,
    "Transporter": 4,
    "Multi": 5,
    "Meloreas": 6,
    "Hengst": 7,
}
EXPECTED_EXE_SHA256 = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
EXPECTED_DAT_SHA256 = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
ANGLE_RE = re.compile(r"angle-(\d{3})(?:-step-\d+)?\.png$")
TARGET_SIZE = (168, 84)
TARGET_CENTER = ((TARGET_SIZE[0] - 1) / 2, (TARGET_SIZE[1] - 1) / 2)
VIEWER_CENTER = ((960 - 1) / 2, (800 - 1) / 2)


@dataclass
class CandidateFrame:
    angle: int
    capture: Path
    silhouette: Image.Image
    offset: tuple[float, float]
    resized: dict[float, Image.Image] = field(default_factory=dict)


@dataclass
class PickerRow:
    label: str
    row: int
    original: Path
    target: Image.Image
    frames: list[CandidateFrame]


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def projection(frame: CandidateFrame, scale: float, dx: float, dy: float) -> Image.Image:
    key = round(scale, 6)
    resized = frame.resized.get(key)
    if resized is None:
        width = max(1, round(frame.silhouette.width * scale))
        height = max(1, round(frame.silhouette.height * scale))
        resized = frame.silhouette.resize((width, height), Image.Resampling.NEAREST)
        frame.resized[key] = resized
    center_x = TARGET_CENTER[0] + frame.offset[0] * scale + dx
    center_y = TARGET_CENTER[1] + frame.offset[1] * scale + dy
    left = round(center_x - (resized.width - 1) / 2)
    top = round(center_y - (resized.height - 1) / 2)
    placed = Image.new("L", TARGET_SIZE, 0)
    placed.paste(resized, (left, top))
    return placed


def load_frame(path: Path) -> CandidateFrame:
    match = ANGLE_RE.search(path.name)
    if match is None:
        raise ValueError(f"not an angle-sweep capture: {path}")
    scene = viewer_mask(path)
    bounds = scene.getbbox()
    if bounds is None:
        raise ValueError(f"empty candidate silhouette: {path}")
    silhouette = scene.crop(bounds)
    center_x = (bounds[0] + bounds[2] - 1) / 2
    center_y = (bounds[1] + bounds[3] - 1) / 2
    return CandidateFrame(
        angle=int(match.group(1)),
        capture=path,
        silhouette=silhouette,
        offset=(center_x - VIEWER_CENTER[0], center_y - VIEWER_CENTER[1]),
    )


def best_at_transform(
    row: PickerRow, scale: float, dx: float, dy: float
) -> tuple[CandidateFrame, float]:
    scored = [
        (frame, iou(row.target, projection(frame, scale, dx, dy)))
        for frame in row.frames
    ]
    return max(scored, key=lambda pair: (pair[1], -pair[0].angle))


def transform_score(
    rows: list[PickerRow],
    scale: float,
    dx: float,
    dy: float,
    fixed_angles: dict[str, int] | None = None,
) -> tuple[float, dict[str, tuple[CandidateFrame, float]]]:
    per_row = {}
    for row in rows:
        if fixed_angles is None:
            best = best_at_transform(row, scale, dx, dy)
        else:
            frame = next(item for item in row.frames if item.angle == fixed_angles[row.label])
            best = (frame, iou(row.target, projection(frame, scale, dx, dy)))
        per_row[row.label] = best
    return sum(value[1] for value in per_row.values()) / len(rows), per_row


def choose_transform(
    rows: list[PickerRow],
    scales: Iterable[float],
    x_offsets: Iterable[int],
    y_offsets: Iterable[int],
    fixed_angles: dict[str, int],
) -> tuple[float, float, float, float]:
    best = (-1.0, 0.0, 0.0, 0.0)
    for scale in scales:
        for dx in x_offsets:
            for dy in y_offsets:
                score, _ = transform_score(rows, scale, dx, dy, fixed_angles)
                candidate = (score, scale, float(dx), float(dy))
                if (candidate[0], -abs(candidate[1] - 1), -abs(candidate[2]) - abs(candidate[3])) > (
                    best[0], -abs(best[1] - 1), -abs(best[2]) - abs(best[3])
                ):
                    best = candidate
    return best


def make_rows(
    originals: list[tuple[str, Path]], angle_report: dict[str, object]
) -> tuple[list[PickerRow], dict[str, int], dict[str, dict[str, object]]]:
    comparisons = angle_report.get("comparisons")
    if not isinstance(comparisons, list):
        raise ValueError("angle report has no comparisons list")
    labels = [label for label, _ in originals]
    if len(labels) != 8 or set(labels) != set(ROW_BY_LABEL):
        raise ValueError("supply exactly one original image for each of the eight picker labels")

    rows = []
    initial_angles = {}
    sampling = {}
    for label, original_path in originals:
        row_index = ROW_BY_LABEL[label]
        match = next((
            item for item in comparisons
            if item.get("original_label") == label
            and item.get("candidate_variant") == f"model{row_index}-v8"
        ), None)
        if match is None:
            raise ValueError(f"angle report has no matching variant-8 row for {label}")
        directory = Path(str(match.get("candidate_directory", "")))
        manifest = json.loads((directory / "sweep.json").read_text(encoding="utf-8"))
        if (manifest.get("model_index") != row_index
                or manifest.get("variant_index") != 8
                or manifest.get("backface_culling", False)
                or manifest.get("executable_sha256") != EXPECTED_EXE_SHA256
                or manifest.get("dat_sha256") != EXPECTED_DAT_SHA256):
            raise ValueError(f"picker sweep manifest is not the pinned unculled model{row_index}-v8 capture")
        frame_paths = sorted(directory.glob("angle-*.png"))
        frames = [load_frame(path) for path in frame_paths if ANGLE_RE.search(path.name)]
        if len(frames) < 2:
            raise ValueError(f"expected an angle sweep for {label}, found {len(frames)} frames")
        if len(frames) != len(manifest.get("captures", [])):
            raise ValueError(f"picker sweep manifest and image count differ for {label}")
        best_matches = match.get("best_matches")
        if not isinstance(best_matches, list) or not best_matches:
            raise ValueError(f"angle report has no normalized best angle for {label}")
        initial_angles[label] = int(best_matches[0]["angle_degrees"])
        scope = str(manifest.get("capture_scope", "full_sweep"))
        if scope == "focused_window":
            profile = {
                "scope": scope,
                "step_degrees": int(manifest["angle_step_degrees"]),
                "center_degrees": int(manifest["focus_center_degrees"]),
                "radius_degrees": int(manifest["focus_radius_degrees"]),
            }
        elif scope == "full_sweep":
            profile = {
                "scope": scope,
                "step_degrees": int(manifest["angle_step_degrees"]),
                "center_degrees": None,
                "radius_degrees": None,
            }
        else:
            raise ValueError(f"unsupported picker angle sampling scope: {scope}")
        sampling[label] = profile
        rows.append(PickerRow(
            label=label,
            row=row_index,
            original=original_path,
            target=picker_mask(original_path),
            frames=frames,
        ))
    rows.sort(key=lambda item: item.row)
    return rows, initial_angles, sampling


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--original-image", action="append", required=True, metavar="LABEL=PATH")
    parser.add_argument("--angle-report", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    originals = [parse_labeled_path(value, "=") for value in args.original_image]
    angle_report = json.loads(args.angle_report.read_text(encoding="utf-8"))
    rows, initial_angles, sampling = make_rows(originals, angle_report)
    scopes = {item["scope"] for item in sampling.values()}
    if len(scopes) != 1:
        raise ValueError("picker angle report mixes full and focused sampling windows")
    scope = next(iter(scopes))
    if scope == "focused_window":
        if any(item["step_degrees"] != 2 for item in sampling.values()):
            raise ValueError("focused projection fit requires 2-degree yaw samples")
        sampling_description = (
            "local 2-degree samples within the recorded ±radius windows around the prior coarse candidates"
        )
    else:
        if any(item["step_degrees"] != 10 for item in sampling.values()):
            raise ValueError("full projection fit requires 10-degree yaw samples")
        sampling_description = "a full revolution sampled every 10 degrees"

    # Coarse fit uses the existing per-row normalized best angles. Then yaw is
    # selected under the shared transform and a local fit refines scale/offset.
    coarse = choose_transform(
        rows,
        (round(0.90 + step * 0.02, 6) for step in range(11)),
        range(-12, 5, 2),
        range(-8, 9, 2),
        initial_angles,
    )
    _, selected = transform_score(rows, coarse[1], coarse[2], coarse[3])
    angles = {label: value[0].angle for label, value in selected.items()}
    local_scales = [round(max(0.80, min(1.20, coarse[1] + step * 0.005)), 6)
                    for step in range(-4, 5)]
    refined = choose_transform(
        rows,
        local_scales,
        range(int(coarse[2]) - 2, int(coarse[2]) + 3),
        range(int(coarse[3]) - 2, int(coarse[3]) + 3),
        angles,
    )
    for _ in range(2):
        _, selected = transform_score(rows, refined[1], refined[2], refined[3])
        angles = {label: value[0].angle for label, value in selected.items()}
        local_scales = [round(max(0.80, min(1.20, refined[1] + step * 0.0025)), 6)
                        for step in range(-4, 5)]
        refined = choose_transform(
            rows,
            local_scales,
            range(round(refined[2]) - 1, round(refined[2]) + 2),
            range(round(refined[3]) - 1, round(refined[3]) + 2),
            angles,
        )
    _, selected = transform_score(rows, refined[1], refined[2], refined[3])
    angles = {label: value[0].angle for label, value in selected.items()}
    final_score, selected = transform_score(rows, refined[1], refined[2], refined[3], angles)

    unadjusted_score, unadjusted = transform_score(rows, 1.0, 0.0, 0.0)
    independent = {}
    for row in rows:
        target_bounds = row.target.getbbox()
        if target_bounds is None:
            raise ValueError(f"empty original picker silhouette: {row.original}")
        target_center = ((target_bounds[0] + target_bounds[2] - 1) / 2,
                         (target_bounds[1] + target_bounds[3] - 1) / 2)
        target_offset = (target_center[0] - TARGET_CENTER[0],
                         target_center[1] - TARGET_CENTER[1])
        best = None
        for frame in row.frames:
            shift_x = target_offset[0] - frame.offset[0]
            shift_y = target_offset[1] - frame.offset[1]
            score = iou(row.target, projection(frame, 1.0, shift_x, shift_y))
            candidate = (frame, score, shift_x, shift_y)
            if best is None or (score, -frame.angle) > (best[1], -best[0].angle):
                best = candidate
        independent[row.label] = best

    independent_mean = sum(value[1] for value in independent.values()) / len(rows)
    improvements = [
        label for label in selected if selected[label][1] > unadjusted[label][1]
    ]
    result = {
        "schema_version": 1,
        "comparison_status": "shared_projection_fit_diagnostic",
        "method": f"uniform scale and translation shared across all eight picker rows; each row may use its best captured yaw from {sampling_description}",
        "angle_sampling": sampling,
        "source_angle_report": str(args.angle_report),
        "source_angle_report_sha256": sha256(args.angle_report),
        "limitations": [
            "This empirical fit is not a recovered native projection or proof of the runtime variant.",
            "It compares thresholded binary silhouettes and does not measure texture pixels, lighting, occlusion, rasterization, or row-run visibility.",
            (
                "Per-row yaw is selected independently inside a local 2-degree window centered on the prior coarse candidate; this is not a global yaw search."
                if scope == "focused_window" else
                "Per-row yaw is independently selected from a full revolution sampled every 10 degrees."
            ),
        ],
        "unadjusted_best_yaw": {
            "mean_iou": round(unadjusted_score, 6),
            "rows": {label: {"yaw_degrees": value[0].angle, "iou": round(value[1], 6)}
                     for label, value in unadjusted.items()},
        },
        "shared_fit": {
            "uniform_scale": round(refined[1], 6),
            "translation_x_px": round(refined[2], 3),
            "translation_y_px": round(refined[3], 3),
            "mean_iou": round(final_score, 6),
            "improved_rows_vs_unadjusted": len(improvements),
            "rows": {label: {"yaw_degrees": value[0].angle, "iou": round(value[1], 6)}
                     for label, value in selected.items()},
        },
        "independent_center_fit": {
            "mean_iou": round(independent_mean, 6),
            "rows": {label: {
                "yaw_degrees": value[0].angle,
                "iou": round(value[1], 6),
                "translation_x_px": round(value[2], 3),
                "translation_y_px": round(value[3], 3),
            } for label, value in independent.items()},
        },
        "original_captures": {row.label: {
            "path": str(row.original),
            "sha256": sha256(row.original),
        } for row in rows},
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(
        f"shared scale={refined[1]:.4f}, translation=({refined[2]:+.1f},{refined[3]:+.1f}) px, "
        f"IoU={final_score:.6f} (unadjusted={unadjusted_score:.6f}, "
        f"independent centers={independent_mean:.6f}); improved {len(improvements)}/8 rows"
    )
    print(f"wrote shared picker projection fit: {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
