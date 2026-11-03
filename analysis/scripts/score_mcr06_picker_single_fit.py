#!/usr/bin/env python3
"""Compare one isolated picker thumbnail with pinned viewer angle sweeps.

This tool measures silhouette candidates only. Its local screen fit is an
empirical diagnostic, not a recovered native projection or a pixel-parity
claim.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

from calibrate_mcr06_picker_projection import ROW_BY_LABEL, load_frame, projection
from score_mcr06_picker_silhouette import (
    iou,
    normalize_mask,
    parse_labeled_path,
    picker_mask,
    scale_preserving_fit,
)


EXPECTED_EXE_SHA256 = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
EXPECTED_DAT_SHA256 = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
FIRST_DAT_IDS = (266, 279, 253, 292, 305, 344, 318, 331)
ANGLE_RE = re.compile(r"angle-(\d{3})(?:-step-\d+)?\.png$")
TARGET_CENTER = ((168 - 1) / 2, (84 - 1) / 2)
CORAL = (255, 127, 96)
CYAN = (70, 220, 234)
WHITE = (244, 246, 250)
PANEL = (31, 38, 49)
TEXT = (235, 239, 245)
MUTED = (178, 190, 204)


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def circular_distance(left: int, right: int) -> int:
    return abs((left - right + 180) % 360 - 180)


def validate_sweep(directory: Path, model_index: int, variant: int) -> dict[str, object]:
    manifest_path = directory / "sweep.json"
    if not manifest_path.is_file():
        raise ValueError(f"candidate sweep has no manifest: {directory}")
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    angle_step = manifest.get("angle_step_degrees")
    capture_names = manifest.get("captures")
    capture_angles = sorted(
        int(match.group(1))
        for name in capture_names or []
        if (match := ANGLE_RE.search(str(name))) is not None
    )
    valid_full_sweep = angle_step == 10 and len(capture_angles) >= 2
    focus_center = manifest.get("focus_center_degrees")
    focus_radius = manifest.get("focus_radius_degrees")
    expected_focused_angles = (
        list(range(focus_center - focus_radius, focus_center + focus_radius + 1, 2))
        if (
            isinstance(focus_center, int)
            and isinstance(focus_radius, int)
            and focus_radius >= 2
            and focus_radius % 2 == 0
            and focus_center % 2 == 0
            and 0 <= focus_center - focus_radius
            and focus_center + focus_radius < 360
        )
        else []
    )
    valid_focused_sweep = (
        angle_step == 2
        and manifest.get("capture_scope") == "focused_window"
        and capture_angles == expected_focused_angles
        and manifest.get("angles_degrees") == expected_focused_angles
        and len(capture_angles) >= 3
        and len(capture_names or []) == len(capture_angles)
    )
    schema_version = manifest.get("schema_version")
    angle_offset = manifest.get("native_picker_angle_offset_degrees", 0)
    valid_offset = (
        schema_version == 1 and angle_offset == 0
    ) or (
        schema_version == 2
        and isinstance(angle_offset, int)
        and not isinstance(angle_offset, bool)
        and -180 <= angle_offset <= 180
    )
    expected_resource = FIRST_DAT_IDS[model_index] + variant
    if (
        not valid_offset
        or manifest.get("capture_type") != "viewer_picker_angle_sweep"
        or manifest.get("model_index") != model_index
        or manifest.get("variant_index") != variant
        or manifest.get("dat_resource_id") != expected_resource
        or manifest.get("executable_sha256") != EXPECTED_EXE_SHA256
        or manifest.get("dat_sha256") != EXPECTED_DAT_SHA256
        or manifest.get("viewer_mode") != "integer_scanline_preview"
        or manifest.get("initial_angle_degrees") != 90
        or not (valid_full_sweep or valid_focused_sweep)
        or manifest.get("backface_culling", False)
    ):
        raise ValueError(f"candidate sweep is not the pinned unculled model{model_index}-v{variant} capture")
    captures = manifest.get("captures")
    if not isinstance(captures, list) or len(captures) < 2:
        raise ValueError(f"candidate sweep manifest has no complete capture list: {directory}")
    expected_names = {str(name) for name in captures}
    observed_names = {path.name for path in directory.glob("angle-*.png")}
    if expected_names != observed_names:
        raise ValueError(f"candidate sweep files do not match the manifest: {directory}")
    return manifest


def candidate_metrics(
    label: str,
    target: Image.Image,
    directory: Path,
    variant: int,
    fit_variant: int | None,
    yaw_radius: int,
    pose_angle: int | None,
    fit_scale_min: float,
    fit_scale_max: float,
    fit_scale_step: float,
    fit_x_radius: int,
    fit_y_radius: int,
) -> dict[str, object]:
    model_index = ROW_BY_LABEL[label]
    manifest = validate_sweep(directory, model_index, variant)
    frames = [
        load_frame(path)
        for path in sorted(directory.glob("angle-*.png"))
        if ANGLE_RE.search(path.name)
    ]
    if len(frames) != len(manifest["captures"]):
        raise ValueError(f"candidate sweep has duplicate or unsupported angle captures: {directory}")

    target_normalized = normalize_mask(target)
    target_bounds = target.getbbox()
    if target_bounds is None:
        raise ValueError("reference picker capture contains no vehicle silhouette")
    target_center = (
        (target_bounds[0] + target_bounds[2] - 1) / 2,
        (target_bounds[1] + target_bounds[3] - 1) / 2,
    )
    target_view_offset = (
        target_center[0] - TARGET_CENTER[0],
        target_center[1] - TARGET_CENTER[1],
    )
    normalized_matches = [
        (iou(target_normalized, normalize_mask(frame.silhouette)), frame)
        for frame in frames
    ]
    normalized_score, normalized_frame = max(
        normalized_matches, key=lambda item: (item[0], -item[1].angle)
    )

    centered_matches = []
    for frame in frames:
        fit = scale_preserving_fit(
            target,
            frame.silhouette,
            target_view_offset,
            frame.offset,
        )
        centered_matches.append((fit["scale_preserving_iou"], frame, fit))
    centered_score, centered_frame, centered_fit = max(
        centered_matches, key=lambda item: (item[0], -item[1].angle)
    )

    pose_center = normalized_frame.angle if pose_angle is None else pose_angle
    pose_frames = [
        frame for frame in frames
        if circular_distance(frame.angle, pose_center) <= yaw_radius
    ]
    if not pose_frames:
        raise ValueError(
            f"candidate sweep has no frame within {yaw_radius} degrees of pose {pose_center}"
        )
    pose_matches = [
        (iou(target_normalized, normalize_mask(frame.silhouette)), frame)
        for frame in pose_frames
    ]
    pose_score, pose_frame = max(
        pose_matches,
        key=lambda item: (
            item[0],
            -circular_distance(item[1].angle, pose_center),
            -item[1].angle,
        ),
    )
    pose_centered = scale_preserving_fit(
        target,
        pose_frame.silhouette,
        target_view_offset,
        pose_frame.offset,
    )

    result: dict[str, object] = {
        "model_index": model_index,
        "variant_index": variant,
        "dat_resource_id": int(manifest["dat_resource_id"]),
        "candidate_directory": directory.as_posix(),
        "sweep_manifest_sha256": sha256(directory / "sweep.json"),
        "sweep_resolution_degrees": int(manifest["angle_step_degrees"]),
        "native_picker_angle_offset_degrees": int(
            manifest.get("native_picker_angle_offset_degrees", 0)
        ),
        "normalized_shape_best": {
            "yaw_degrees": normalized_frame.angle,
            "iou": round(normalized_score, 6),
        },
        "captured_scale_centered_best": {
            "yaw_degrees": centered_frame.angle,
            "iou": round(centered_score, 6),
            "bbox_width_ratio": centered_fit["bbox_width_ratio"],
            "bbox_height_ratio": centered_fit["bbox_height_ratio"],
        },
        "pose_window_best": {
            "center_degrees": pose_center,
            "sweep_yaw_degrees": pose_frame.angle,
            "distance_from_center_degrees": circular_distance(pose_frame.angle, pose_center),
            "normalized_shape_iou": round(pose_score, 6),
            "captured_scale_centered_iou": pose_centered["scale_preserving_iou"],
        },
    }

    if variant == fit_variant:
        fit_scales = tuple(
            round(fit_scale_min + index * fit_scale_step, 6)
            for index in range(int(round((fit_scale_max - fit_scale_min) / fit_scale_step)) + 1)
        )
        fit_x = range(-fit_x_radius, fit_x_radius + 1)
        fit_y = range(-fit_y_radius, fit_y_radius + 1)
        baseline = iou(target, projection(pose_frame, 1.0, 0.0, 0.0))
        best = (-1.0, 0, 0.0, 0, 0, 0, 1.0, 0, 0)
        for frame in pose_frames:
            for scale in fit_scales:
                for dx in fit_x:
                    for dy in fit_y:
                        score = iou(target, projection(frame, scale, dx, dy))
                        candidate = (
                            score,
                            -circular_distance(frame.angle, pose_center),
                            -abs(scale - 1.0),
                            -abs(dx) - abs(dy),
                            -frame.angle,
                            scale,
                            dx,
                            dy,
                        )
                        if candidate > best:
                            best = candidate
        result["unit_projection_at_pose_window_best"] = {
            "yaw_degrees": pose_frame.angle,
            "iou": round(baseline, 6),
        }
        result["local_fit"] = {
            "yaw_degrees": -best[4],
            "uniform_scale": round(best[5], 6),
            "translation_x_px": best[6],
            "translation_y_px": best[7],
            "iou": round(best[0], 6),
            "delta_from_unit_projection": round(best[0] - baseline, 6),
            "search": {
                "center_yaw_degrees": pose_center,
                "yaw_radius_degrees": yaw_radius,
                "sweep_resolution_degrees": int(manifest["angle_step_degrees"]),
                "scale_min": fit_scales[0],
                "scale_max": fit_scales[-1],
                "scale_step": fit_scale_step,
                "translation_x_px": [-fit_x_radius, fit_x_radius],
                "translation_y_px": [-fit_y_radius, fit_y_radius],
            },
        }
    return result


def mask_overlay(reference: Image.Image, candidate: Image.Image | None = None) -> Image.Image:
    image = Image.new("RGB", reference.size, PANEL)
    output = image.load()
    ref = reference.load()
    cand = candidate.load() if candidate is not None else None
    for y in range(reference.height):
        for x in range(reference.width):
            is_reference = ref[x, y] != 0
            is_candidate = cand is not None and cand[x, y] != 0
            if is_reference and is_candidate:
                output[x, y] = WHITE
            elif is_reference:
                output[x, y] = CORAL
            elif is_candidate:
                output[x, y] = CYAN
    return image.resize((reference.width * 2, reference.height * 2), Image.Resampling.NEAREST)


def load_font(size: int):
    for candidate in (
        Path("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"),
        Path("/usr/share/fonts/truetype/liberation2/LiberationSans-Regular.ttf"),
    ):
        if candidate.is_file():
            return ImageFont.truetype(str(candidate), size)
    return ImageFont.load_default()


def render_overlay(
    target: Image.Image,
    fit_frame,
    fit: dict[str, object],
    output: Path,
) -> None:
    width, height = 3 * 336 + 4 * 24, 286
    image = Image.new("RGB", (width, height), PANEL)
    draw = ImageDraw.Draw(image)
    title = load_font(18)
    body = load_font(13)
    columns = (24, 384, 744)
    fitted = projection(
        fit_frame,
        float(fit["uniform_scale"]),
        float(fit["translation_x_px"]),
        float(fit["translation_y_px"]),
    )
    baseline = projection(fit_frame, 1.0, 0.0, 0.0)
    panels = (mask_overlay(target), mask_overlay(target, baseline), mask_overlay(target, fitted))
    headings = ("Original picker silhouette", "Viewer at unit fit", "Local screen fit")
    for x, panel, heading in zip(columns, panels, headings):
        draw.text((x, 16), heading, fill=TEXT, font=title)
        image.paste(panel, (x, 48))
    draw.text((24, 236), "Coral: reference only   Cyan: viewer only   White: overlap", fill=MUTED, font=body)
    draw.text(
        (24, 258),
        f"Yaw {fit['yaw_degrees']}°  scale {float(fit['uniform_scale']):.3f}  "
        f"shift ({int(fit['translation_x_px']):+d}, {int(fit['translation_y_px']):+d}) px  "
        f"IoU {float(fit['iou']):.6f}",
        fill=TEXT,
        font=body,
    )
    output.parent.mkdir(parents=True, exist_ok=True)
    image.save(output, format="PNG", optimize=True)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--label", required=True, choices=sorted(ROW_BY_LABEL))
    parser.add_argument("--original-image", required=True, type=Path)
    parser.add_argument("--candidate", action="append", required=True, metavar="VARIANT=DIR")
    parser.add_argument("--fit-variant", type=int)
    parser.add_argument("--yaw-radius", type=int, default=10)
    parser.add_argument(
        "--pose-angle",
        type=int,
        help="center pose-window metrics and local fit on an observed runtime angle",
    )
    parser.add_argument("--fit-scale-min", type=float, default=0.90)
    parser.add_argument("--fit-scale-max", type=float, default=1.10)
    parser.add_argument("--fit-scale-step", type=float, default=0.005)
    parser.add_argument("--fit-x-radius", type=int, default=6)
    parser.add_argument("--fit-y-radius", type=int, default=4)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--overlay", type=Path)
    args = parser.parse_args()
    if args.yaw_radius < 0 or args.yaw_radius > 180:
        parser.error("--yaw-radius must be between 0 and 180")
    if args.pose_angle is not None and not 0 <= args.pose_angle < 360:
        parser.error("--pose-angle must be between 0 and 359")
    if (
        args.fit_scale_min <= 0
        or args.fit_scale_max < args.fit_scale_min
        or args.fit_scale_step <= 0
        or args.fit_x_radius < 0
        or args.fit_y_radius < 0
    ):
        parser.error("local-fit scale bounds must be positive and ordered; translation radii cannot be negative")
    scale_intervals = (args.fit_scale_max - args.fit_scale_min) / args.fit_scale_step
    if abs(scale_intervals - round(scale_intervals)) > 1e-6:
        parser.error("fit scale range must be divisible by --fit-scale-step")
    candidates = []
    for value in args.candidate:
        try:
            raw_variant, raw_directory = value.split("=", 1)
            variant = int(raw_variant)
        except ValueError:
            parser.error(f"candidate must be VARIANT=DIR, got {value!r}")
        directory = Path(raw_directory)
        if not 0 <= variant <= 12 or not directory.is_dir():
            parser.error(f"invalid candidate variant or directory: {value!r}")
        candidates.append((variant, directory))
    variants = [variant for variant, _ in candidates]
    if len(set(variants)) != len(variants):
        parser.error("candidate variants must be unique")
    if args.fit_variant is not None and args.fit_variant not in variants:
        parser.error("--fit-variant must name one supplied candidate")

    target = picker_mask(args.original_image)
    results = [
        candidate_metrics(
            args.label,
            target,
            directory,
            variant,
            args.fit_variant,
            args.yaw_radius,
            args.pose_angle,
            args.fit_scale_min,
            args.fit_scale_max,
            args.fit_scale_step,
            args.fit_x_radius,
            args.fit_y_radius,
        )
        for variant, directory in candidates
    ]
    fit_result = next(
        (item for item in results if item["variant_index"] == args.fit_variant), None
    )
    report = {
        "schema_version": 1,
        "comparison_status": "qualitative_only",
        "metric": "binary silhouette intersection over union",
        "limitations": [
            "This report compares silhouettes and does not compare texture colors, lighting, row masks, or final pixels.",
            "The local scale and translation search is an empirical fit, not a recovered native projection.",
            "This scoring report does not determine runtime DAT selection; the separate process-memory material probe must be cited for that evidence.",
        ],
        "reference": {
            "label": args.label,
            "model_index": ROW_BY_LABEL[args.label],
            "capture": args.original_image.as_posix(),
            "capture_sha256": sha256(args.original_image),
        },
        "candidates": results,
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    if args.overlay is not None:
        if fit_result is None:
            parser.error("--overlay requires --fit-variant")
        fit = fit_result.get("local_fit")
        if not isinstance(fit, dict):
            raise ValueError("fit variant has no local fit result")
        directory = Path(str(fit_result["candidate_directory"]))
        angle = int(fit["yaw_degrees"])
        frame_path = next(
            (path for path in directory.glob(f"angle-{angle:03d}*.png")), None
        )
        if frame_path is None:
            raise ValueError(f"fitted angle capture is missing from {directory}")
        render_overlay(target, load_frame(frame_path), fit, args.overlay)
    print(f"wrote picker comparison: {args.output}")
    if args.overlay is not None:
        print(f"wrote picker comparison overlay: {args.overlay}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
