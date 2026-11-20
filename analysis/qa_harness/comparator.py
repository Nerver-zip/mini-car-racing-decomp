"""Telemetry alignment, divergence localization, image metrics, and PNG triptychs."""

from __future__ import annotations

import dataclasses
import json
import math
import struct
import zlib
from pathlib import Path

from .native_adapter import NativeTickRecord
from .telemetry import QaTelemetryRecord, classify_original_run, mask_to_original_input

DEFAULT_TOLERANCES = {
    "pos_x_delta": 0.05,
    "pos_y_delta": 0.05,
    "planar_rel_dist": 0.05,
    "speed": 0.10,
    "yaw_rad": 0.02,
    # Vertical channels (original_vehicle_state schema only). pos_z shares the
    # world units of the planar raw-pose bound; vel_z shares the units/second of
    # the speed bound. They gate ramp/jump/landing acceptance (GOAL MCR-10
    # section 8: Z and vertical velocity need an explicit, justified bound).
    "pos_z_delta": 0.05,
    "vel_z_delta": 0.10,
}


def read_ppm(path: Path) -> tuple[int, int, bytes]:
    data = path.read_bytes()
    idx = 0
    n = len(data)
    tokens: list[bytes] = []
    while len(tokens) < 4:
        while idx < n and data[idx] in b" \t\r\n":
            idx += 1
        if idx >= n:
            raise ValueError(f"Truncated PPM header in {path}")
        if data[idx : idx + 1] == b"#":
            while idx < n and data[idx : idx + 1] not in b"\r\n":
                idx += 1
            continue
        start = idx
        while idx < n and data[idx] not in b" \t\r\n#":
            idx += 1
        tokens.append(data[start:idx])
    magic, w_tok, h_tok, max_tok = tokens
    if magic != b"P6":
        raise ValueError(f"Expected P6 binary PPM in {path}, got {magic!r}")
    width, height, maxval = int(w_tok), int(h_tok), int(max_tok)
    if maxval != 255:
        raise ValueError(f"Expected maxval=255 in {path}, got {maxval}")
    if idx < n and data[idx] in b" \t\r\n":
        idx += 1
    expected_len = width * height * 3
    pixels = data[idx:]
    if len(pixels) < expected_len:
        raise ValueError(
            f"Truncated PPM pixel payload in {path}: {len(pixels)} < {expected_len}"
        )
    return width, height, pixels[:expected_len]


def _png_chunk(tag: bytes, payload: bytes) -> bytes:
    crc = zlib.crc32(tag)
    crc = zlib.crc32(payload, crc) & 0xFFFFFFFF
    return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", crc)


def write_png(path: Path, width: int, height: int, rgb: bytes) -> None:
    if len(rgb) != width * height * 3:
        raise ValueError(
            f"RGB payload size {len(rgb)} does not match {width}x{height}x3"
        )
    stride = width * 3
    raw = bytearray((stride + 1) * height)
    for y in range(height):
        src_off = y * stride
        dst_off = y * (stride + 1)
        raw[dst_off] = 0  # filter type 0 (None)
        raw[dst_off + 1 : dst_off + 1 + stride] = rgb[src_off : src_off + stride]

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    idat = zlib.compress(bytes(raw), level=6)
    png = b"\x89PNG\r\n\x1a\n" + _png_chunk(b"IHDR", ihdr) + _png_chunk(b"IDAT", idat) + _png_chunk(b"IEND", b"")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(png)


def crop_rgb_top(
    width: int, height: int, rgb: bytes, target_width: int, target_height: int
) -> tuple[int, int, bytes]:
    if width == target_width and height == target_height:
        return width, height, rgb
    if width == target_width and height > target_height:
        return target_width, target_height, rgb[: target_width * target_height * 3]
    out_w = min(width, target_width)
    out_h = min(height, target_height)
    out = bytearray(out_w * out_h * 3)
    src_stride = width * 3
    dst_stride = out_w * 3
    for y in range(out_h):
        out[y * dst_stride : (y + 1) * dst_stride] = rgb[
            y * src_stride : y * src_stride + dst_stride
        ]
    return out_w, out_h, bytes(out)


def ppm_to_png(ppm_path: Path, png_path: Path) -> tuple[int, int]:
    w, h, rgb = read_ppm(ppm_path)
    write_png(png_path, w, h, rgb)
    return w, h


def compare_and_render_triptych(
    orig_ppm: Path, native_ppm: Path, out_png: Path, *, amp: int = 4
) -> dict:
    ow, oh, orgb = read_ppm(orig_ppm)
    nw, nh, nrgb = read_ppm(native_ppm)
    # Match viewport height (e.g. Native 640x480 top-cropped to Original 640x460).
    w = min(ow, nw)
    h = min(oh, nh)
    ow, oh, orgb = crop_rgb_top(ow, oh, orgb, w, h)
    nw, nh, nrgb = crop_rgb_top(nw, nh, nrgb, w, h)

    trip_w = w * 3
    trip = bytearray(trip_w * h * 3)
    row_bytes = w * 3
    trip_stride = trip_w * 3

    sum_abs = 0
    sum_sq = 0
    pixels_gt8 = 0
    n_pixels = w * h

    for y in range(h):
        o_row = orgb[y * row_bytes : (y + 1) * row_bytes]
        n_row = nrgb[y * row_bytes : (y + 1) * row_bytes]
        d_base = y * trip_stride
        trip[d_base : d_base + row_bytes] = o_row
        trip[d_base + row_bytes : d_base + 2 * row_bytes] = n_row
        diff_off = d_base + 2 * row_bytes
        for x in range(w):
            p = x * 3
            dr = abs(o_row[p] - n_row[p])
            dg = abs(o_row[p + 1] - n_row[p + 1])
            db = abs(o_row[p + 2] - n_row[p + 2])
            sum_abs += dr + dg + db
            sum_sq += dr * dr + dg * dg + db * db
            if max(dr, dg, db) > 8:
                pixels_gt8 += 1
            trip[diff_off + p] = min(255, dr * amp)
            trip[diff_off + p + 1] = min(255, dg * amp)
            trip[diff_off + p + 2] = min(255, db * amp)

    write_png(out_png, trip_w, h, bytes(trip))
    total_channels = max(1, n_pixels * 3)
    return {
        "orig_ppm": str(orig_ppm),
        "native_ppm": str(native_ppm),
        "triptych_png": str(out_png),
        "width": w,
        "height": h,
        "mae_rgb": sum_abs / total_channels,
        "rmse_rgb": math.sqrt(sum_sq / total_channels),
        "pct_pixels_maxdiff_gt8": 100.0 * pixels_gt8 / max(1, n_pixels),
    }


def _wrap_angle(rad: float) -> float:
    return math.atan2(math.sin(rad), math.cos(rad))


@dataclasses.dataclass(slots=True)
class DivergenceFinding:
    sim_tick: int
    channel: str
    original_value: float
    native_value: float
    abs_diff: float
    tolerance: float


def compare_runs(
    original_records: list[QaTelemetryRecord],
    native_records: list[NativeTickRecord],
    *,
    orig_frames_dir: Path | None = None,
    native_frames_dir: Path | None = None,
    out_dir: Path,
    tolerances: dict[str, float] | None = None,
    native_mode: str = "unknown",
    native_schema: str = "mcr09_vehicle_state",
    native_note: str = "",
    expected_ticks: int | None = None,
    all_original_records: list[QaTelemetryRecord] | None = None,
    allow_false_start: bool = False,
    original_semantics_version: int = 0,
) -> dict:
    if not original_records:
        raise ValueError("Cannot compare empty Original telemetry record list")
    if not native_records:
        raise ValueError("Cannot compare empty Native telemetry record list")
    if expected_ticks is not None and len(original_records) != expected_ticks:
        raise ValueError(
            f"Truncated Original telemetry: got {len(original_records)} sim ticks, expected {expected_ticks}"
        )
    if len(original_records) != len(native_records):
        raise ValueError(
            f"Original/Native tick count mismatch: Original={len(original_records)}, Native={len(native_records)}"
        )

    for idx, (o, n) in enumerate(zip(original_records, native_records)):
        if o.sim_tick_index != idx:
            raise ValueError(
                f"Non-contiguous Original sim_tick_index at position {idx}: got {o.sim_tick_index}"
            )
        if n.tick != idx + 1:
            raise ValueError(
                f"Non-contiguous Native tick at position {idx}: got {n.tick} (expected {idx + 1})"
            )
        for val in (
            o.pos_x, o.pos_y, o.pos_z, o.planar_vx, o.planar_vy, o.speed, o.yaw,
            o.vel_z,
            n.map_x_units, n.map_y_units, n.pos_z, n.vel_x, n.vel_y, n.vel_z,
            n.forward_speed_units_per_second, n.heading_radians,
        ):
            if not math.isfinite(val):
                raise ValueError(f"Non-finite telemetry value encountered at sim_tick={idx}")

    run_status = classify_original_run(
        all_original_records if all_original_records is not None else original_records
    )
    if run_status["false_start_detected"] and not allow_false_start:
        raise ValueError(
            "Pre-green false start detected in Original telemetry "
            f"(sim_tick={run_status['false_start_sim_tick']}, "
            f"call_seq={run_status['false_start_call_seq']}, "
            f"max_speed={run_status['max_speed']:.4f}); pass --allow-false-start to compare intentionally"
        )

    tols = dict(DEFAULT_TOLERANCES)
    if tolerances:
        tols.update(tolerances)

    out_dir.mkdir(parents=True, exist_ok=True)
    # Original sim_tick_index k represents state after step k (1st..N-th step),
    # matching Native tick k + 1 in native diagnostic CSV.
    n_aligned = len(original_records)
    first_raw_div: DivergenceFinding | None = None
    first_rel_div: DivergenceFinding | None = None

    max_abs = {
        "raw_pos_dist": 0.0,
        "rel_pos_dist": 0.0,
        "speed_diff": 0.0,
        "yaw_diff_rad": 0.0,
    }
    if native_schema == "original_vehicle_state":
        max_abs.update({
            "pos_z_diff": 0.0,
            "planar_vel_diff": 0.0,
            "raw_yaw_diff_rad": 0.0,
        })
        # vel_z is only comparable when the original record reads the dynamics
        # vertical velocity car+0x748 (telemetry semantics >= 2); earlier
        # captures carry the decaying +0x720 seed-triple member in that slot.
        if original_semantics_version >= 2:
            max_abs["vel_z_diff"] = 0.0
    max_tick = {k: 0 for k in max_abs}
    per_tick_rows: list[dict] = []

    o0 = original_records[0]
    n0 = native_records[0]
    orig_x0, orig_y0 = o0.pos_x, o0.pos_y
    orig_yaw0 = o0.yaw
    nat_x0, nat_y0 = n0.map_x_units, n0.map_y_units
    nat_yaw0 = n0.heading_radians

    for i in range(n_aligned):
        o = original_records[i]
        n = native_records[i]

        raw_dx = o.pos_x - n.map_x_units
        raw_dy = o.pos_y - n.map_y_units
        raw_dist = math.hypot(raw_dx, raw_dy)

        o_rel_x = o.pos_x - orig_x0
        o_rel_y = o.pos_y - orig_y0
        n_rel_x = n.map_x_units - nat_x0
        n_rel_y = n.map_y_units - nat_y0
        rel_dist = math.hypot(o_rel_x - n_rel_x, o_rel_y - n_rel_y)

        spd_diff = abs(o.speed - n.forward_speed_units_per_second)
        yaw_diff = abs(_wrap_angle((o.yaw - orig_yaw0) - (n.heading_radians - nat_yaw0)))

        if raw_dist > max_abs["raw_pos_dist"]:
            max_abs["raw_pos_dist"] = raw_dist
            max_tick["raw_pos_dist"] = o.sim_tick_index
        if rel_dist > max_abs["rel_pos_dist"]:
            max_abs["rel_pos_dist"] = rel_dist
            max_tick["rel_pos_dist"] = o.sim_tick_index
        if spd_diff > max_abs["speed_diff"]:
            max_abs["speed_diff"] = spd_diff
            max_tick["speed_diff"] = o.sim_tick_index
        if yaw_diff > max_abs["yaw_diff_rad"]:
            max_abs["yaw_diff_rad"] = yaw_diff
            max_tick["yaw_diff_rad"] = o.sim_tick_index

        pos_z_diff = abs(o.pos_z - n.pos_z)
        planar_vel_diff = math.hypot(o.planar_vx - n.vel_x, o.planar_vy - n.vel_y)
        raw_yaw_diff = abs(_wrap_angle(o.yaw - n.heading_radians))
        if native_schema == "original_vehicle_state":
            if pos_z_diff > max_abs["pos_z_diff"]:
                max_abs["pos_z_diff"] = pos_z_diff
                max_tick["pos_z_diff"] = o.sim_tick_index
            if "vel_z_diff" in max_abs:
                vel_z_diff = abs(o.vel_z - n.vel_z)
                if vel_z_diff > max_abs["vel_z_diff"]:
                    max_abs["vel_z_diff"] = vel_z_diff
                    max_tick["vel_z_diff"] = o.sim_tick_index
            if planar_vel_diff > max_abs["planar_vel_diff"]:
                max_abs["planar_vel_diff"] = planar_vel_diff
                max_tick["planar_vel_diff"] = o.sim_tick_index
            if raw_yaw_diff > max_abs["raw_yaw_diff_rad"]:
                max_abs["raw_yaw_diff_rad"] = raw_yaw_diff
                max_tick["raw_yaw_diff_rad"] = o.sim_tick_index

        if first_raw_div is None:
            for ch, oval, nval, diff, tol in (
                ("raw_planar_pos", math.hypot(o.pos_x, o.pos_y), math.hypot(n.map_x_units, n.map_y_units), raw_dist, tols["planar_rel_dist"]),
                ("raw_yaw_rad", o.yaw, n.heading_radians, raw_yaw_diff, tols["yaw_rad"]),
                ("raw_pos_z", o.pos_z, n.pos_z, pos_z_diff, tols["pos_z_delta"]),
            ):
                if ch != "raw_planar_pos" and native_schema != "original_vehicle_state":
                    continue
                if diff > tol:
                    first_raw_div = DivergenceFinding(
                        o.sim_tick_index, ch, oval, nval, diff, tol
                    )
                    break

        if first_rel_div is None:
            push_ticks_diff = abs(o.push_ticks - n.push_ticks)
            for ch, oval, nval, diff, tol in (
                ("rel_planar_disp", math.hypot(o_rel_x, o_rel_y), math.hypot(n_rel_x, n_rel_y), rel_dist, tols["planar_rel_dist"]),
                ("speed", o.speed, n.forward_speed_units_per_second, spd_diff, tols["speed"]),
                ("rel_yaw_rad", o.yaw - orig_yaw0, n.heading_radians - nat_yaw0, yaw_diff, tols["yaw_rad"]),
                ("vel_z", o.vel_z, n.vel_z, abs(o.vel_z - n.vel_z), tols["vel_z_delta"]),
                ("booster_push_ticks", o.push_ticks, n.push_ticks, push_ticks_diff, 0.5),
            ):
                if ch == "vel_z" and (
                    native_schema != "original_vehicle_state"
                    or original_semantics_version < 2
                ):
                    continue
                # The push counter slot carried the coordinator lap total in
                # pre-extension captures; enforce equality only when the
                # original manifest declares the extended shim semantics.
                if ch == "booster_push_ticks" and original_semantics_version < 2:
                    continue
                if diff > tol:
                    first_rel_div = DivergenceFinding(
                        o.sim_tick_index, ch, oval, nval, diff, tol
                    )
                    break

        if i < 5 or i == n_aligned - 1 or i % 30 == 0:
            row = {
                "sim_tick": o.sim_tick_index,
                "native_tick": n.tick,
                "orig_pos": [round(o.pos_x, 6), round(o.pos_y, 6), round(o.pos_z, 6)],
                "native_pos": (
                    [round(n.map_x_units, 6), round(n.map_y_units, 6), round(n.pos_z, 6)]
                    if native_schema == "original_vehicle_state"
                    else [round(n.map_x_units, 6), round(n.map_y_units, 6)]
                ),
                "orig_speed": round(o.speed, 6),
                "native_speed": round(n.forward_speed_units_per_second, 6),
                "orig_yaw": round(o.yaw, 6),
                "native_yaw": round(n.heading_radians, 6),
                "rel_disp_dist": round(rel_dist, 6),
                "speed_diff": round(spd_diff, 6),
                "yaw_diff_rad": round(yaw_diff, 6),
                # `orig_surface` is the original face layer `car+0x7b8`, not
                # the surface profile selector `car+0x7c8`; keep both explicit.
                "orig_surface": o.surface_layer,
                "orig_surface_layer": o.surface_layer,
                "orig_surface_index": o.surface_index,
                "orig_on_ground": o.is_on_ground,
            }
            if native_schema == "original_vehicle_state":
                orig_steer, _orig_throt, _ = mask_to_original_input(o.input_mask)
                row.update({
                    "pos_z_diff": round(pos_z_diff, 6),
                    "planar_vel_diff": round(planar_vel_diff, 6),
                    "raw_yaw_diff_rad": round(raw_yaw_diff, 6),
                    "orig_face_idx": o.ground_face_idx,
                    "native_face_id": n.face_id,
                    "orig_input_steer": orig_steer,
                    "native_input_steer": n.input_steering,
                    "native_grip": n.grip,
                    "orig_health": o.current_health,
                    "native_health": n.health,
                    # Original `current_layer` is `car+0xb60` (the face-id
                    # copy); native `layer` is the selected face material.
                    # `surface_index` is the comparable profile selector.
                    "orig_layer": o.current_layer,
                    "native_layer": n.layer,
                    "native_surface_index": n.surface_index,
                })
                if original_semantics_version >= 2:
                    row.update({
                        "vel_z_diff": round(abs(o.vel_z - n.vel_z), 6),
                        "orig_vel_z": round(o.vel_z, 6),
                        "native_vel_z": round(n.vel_z, 6),
                        "orig_push_ticks": o.push_ticks,
                        "native_push_ticks": n.push_ticks,
                    })
            per_tick_rows.append(row)

    image_diffs: list[dict] = []
    if orig_frames_dir and native_frames_dir and orig_frames_dir.is_dir():
        triptych_dir = out_dir / "triptychs"
        for orig_ppm in sorted(orig_frames_dir.glob("frame_*.ppm")):
            stem = orig_ppm.stem
            try:
                sim_tick = int(stem.split("_")[1])
            except (IndexError, ValueError):
                continue
            # Prefer exact native_(sim_tick+1) or exact native_sim_tick fallback.
            cand_a = native_frames_dir / f"native_{sim_tick + 1:06d}.ppm"
            cand_b = native_frames_dir / f"native_{sim_tick:06d}.ppm"
            nat_ppm = cand_a if cand_a.is_file() else (cand_b if cand_b.is_file() else None)
            if nat_ppm is not None:
                out_png = triptych_dir / f"triptych_{sim_tick:06d}.png"
                stats = compare_and_render_triptych(orig_ppm, nat_ppm, out_png)
                stats["sim_tick"] = sim_tick
                image_diffs.append(stats)

    report = {
        "native_mode": native_mode,
        "native_schema": native_schema,
        "native_note": native_note,
        "original_run_status": run_status,
        "original_sim_ticks": len(original_records),
        "native_ticks": len(native_records),
        "aligned_ticks": n_aligned,
        "tolerances": tols,
        "original_origin": {"pos_x": orig_x0, "pos_y": orig_y0, "yaw": orig_yaw0},
        "native_origin": {"map_x": nat_x0, "map_y": nat_y0, "yaw": nat_yaw0},
        "max_abs": max_abs,
        "max_abs_tick": max_tick,
        "first_raw_divergence": dataclasses.asdict(first_raw_div) if first_raw_div else None,
        "first_relative_divergence": dataclasses.asdict(first_rel_div) if first_rel_div else None,
        "sampled_ticks": per_tick_rows,
        "image_comparisons": image_diffs,
    }
    (out_dir / "diff_report.json").write_text(
        json.dumps(report, indent=2) + "\n", encoding="utf-8"
    )
    (out_dir / "diff_report.md").write_text(
        format_report_markdown(report), encoding="utf-8"
    )
    return report


def format_report_markdown(report: dict) -> str:
    run_status = report.get("original_run_status", {})
    lines = [
        "# Original vs Native Differential QA Report",
        "",
        f"- **Native backend:** `{report['native_mode']}` (schema `{report.get('native_schema', 'unknown')}`)",
        f"- **Original run classification:** `{run_status.get('outcome', 'unknown')}` "
        f"(green_ticks=`{run_status.get('green_light_sim_ticks', 0)}`, "
        f"pre_green_ticks=`{run_status.get('pre_green_sim_ticks', 0)}`, "
        f"max_speed=`{run_status.get('max_speed', 0.0):.4f}`)",
        f"- **Aligned ticks:** `{report['aligned_ticks']}` "
        f"(Original `{report['original_sim_ticks']}`, Native `{report['native_ticks']}`)",
    ]
    if report.get("native_note"):
        lines.append(f"- **Note:** {report['native_note']}")
    lines.extend(["", "## First Divergence Summary", ""])
    for label, key in (
        ("Raw world pose", "first_raw_divergence"),
        ("Spawn-relative kinematics", "first_relative_divergence"),
    ):
        d = report.get(key)
        if d is None:
            lines.append(f"- **{label}:** MATCH within tolerances")
        else:
            lines.append(
                f"- **{label}:** tick `{d['sim_tick']}` channel `{d['channel']}` "
                f"(orig=`{d['original_value']:.6f}`, native=`{d['native_value']:.6f}`, "
                f"diff=`{d['abs_diff']:.6f}` > tol=`{d['tolerance']}`)"
            )

    lines.extend(["", "## Peak Absolute Deltas", ""])
    for k, val in report["max_abs"].items():
        t = report["max_abs_tick"][k]
        lines.append(f"- `{k}`: `{val:.6f}` at `sim_tick={t}`")

    if report["sampled_ticks"]:
        lines.extend([
            "",
            "## Sampled Aligned Trajectory",
            "",
            "| sim_tick | orig (x, y) | native (x, y) | orig speed | native speed | rel_disp_dist | yaw_diff_rad |",
            "| ---: | --- | --- | ---: | ---: | ---: | ---: |",
        ])
        for row in report["sampled_ticks"]:
            ox, oy = row["orig_pos"][0], row["orig_pos"][1]
            nx, ny = row["native_pos"][0], row["native_pos"][1]
            lines.append(
                f"| {row['sim_tick']} | ({ox:.3f}, {oy:.3f}) | ({nx:.3f}, {ny:.3f}) "
                f"| {row['orig_speed']:.3f} | {row['native_speed']:.3f} "
                f"| {row['rel_disp_dist']:.3f} | {row['yaw_diff_rad']:.4f} |"
            )
        if report["sampled_ticks"] and report["sampled_ticks"][0].get("vel_z_diff") is not None:
            lines.extend([
                "",
                "### Vertical channels (original_vehicle_state schema)",
                "",
                "| sim_tick | orig z | native z | pos_z_diff | orig vel_z | native vel_z | vel_z_diff | orig face | native face | orig surface idx | native surface idx | orig push | native push |",
                "| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |",
            ])
            for row in report["sampled_ticks"]:
                lines.append(
                    f"| {row['sim_tick']} | {row['orig_pos'][2]:.4f} | {row['native_pos'][2]:.4f} "
                    f"| {row['pos_z_diff']:.6f} | {row['orig_vel_z']:.4f} | {row['native_vel_z']:.4f} "
                    f"| {row['vel_z_diff']:.6f} | {row['orig_face_idx']} | {row['native_face_id']} "
                    f"| {row['orig_surface_index']} | {row['native_surface_index']} "
                    f"| {row['orig_push_ticks']} | {row['native_push_ticks']} |"
                )

    if report["image_comparisons"]:
        lines.extend([
            "",
            "## Frame Triptychs (`Original | Native | 4x AbsDiff`)",
            "",
            "| sim_tick | size | MAE (RGB) | RMSE (RGB) | px diff > 8 (%) | output |",
            "| ---: | --- | ---: | ---: | ---: | --- |",
        ])
        for im in report["image_comparisons"]:
            lines.append(
                f"| {im['sim_tick']} | {im['width']}x{im['height']} | {im['mae_rgb']:.2f} "
                f"| {im['rmse_rgb']:.2f} | {im['pct_pixels_maxdiff_gt8']:.2f}% | `{im['triptych_png']}` |"
            )
    return "\n".join(lines) + "\n"
