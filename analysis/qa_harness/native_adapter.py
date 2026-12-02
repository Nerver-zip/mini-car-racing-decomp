"""Branch-adaptive runner for native mcr_race_viewer differential checks."""

from __future__ import annotations

import csv
import dataclasses
import os
import re
import shutil
import subprocess
import time
from pathlib import Path
from typing import Iterable

from .telemetry import (
    _recontext_original_replay,
    compute_original_vehicle_parameters,
    compute_original_initial_state_and_digest,
    detect_replay_format,
    mcrtrace_to_original_replay,
    original_replay_to_mcrtrace,
    parse_original_replay_header,
    resolve_vehicle_resource_id,
)

REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_VIEWER_CANDIDATES = (
    REPO_ROOT / "build" / "dev" / "mcr_race_viewer",
    REPO_ROOT / "build" / "default" / "mcr_race_viewer",
    REPO_ROOT / "build" / "mcr_race_viewer",
)


@dataclasses.dataclass(frozen=True, slots=True)
class NativeCapabilities:
    viewer_path: Path
    supports_drive_replay: bool
    supports_original_drive_replay: bool
    supports_legacy_drive_replay: bool
    supports_diagnostic_trace: bool
    supports_drive_capture_at: bool


@dataclasses.dataclass(slots=True)
class NativeTickRecord:
    tick: int
    map_x_units: float
    map_y_units: float
    heading_radians: float
    steering_angle_radians: float
    forward_speed_units_per_second: float
    pos_z: float = 0.0
    vel_x: float = 0.0
    vel_y: float = 0.0
    vel_z: float = 0.0
    pitch: float = 0.0
    roll: float = 0.0
    input_steering: float = 0.0
    input_throttle: float = 0.0
    grip: int = 1
    contact: int = 2
    face_id: int = -1
    surface_index: int = 0
    barrier_collision: int = 0
    skid_segments: int = 0
    health: int = 80
    max_health: int = 80
    layer: int = 0
    car_active: int = 1
    respawn_timer: int = 0
    booster_timer: int = 0
    oil_spin_active: int = 0
    push_ticks: int = 0


@dataclasses.dataclass(slots=True)
class NativeRunResult:
    mode: str
    schema: str
    viewer_path: Path
    mcrtrace_path: Path
    diagnostic_csv_path: Path
    captures: dict[int, Path]
    records: list[NativeTickRecord]
    duration_s: float
    note: str = ""


def discover_native_viewer(explicit_path: Path | None = None) -> Path:
    if explicit_path is not None:
        if not explicit_path.is_file():
            raise FileNotFoundError(f"mcr_race_viewer not found at {explicit_path}")
        return explicit_path
    for candidate in DEFAULT_VIEWER_CANDIDATES:
        if candidate.is_file():
            return candidate
    raise FileNotFoundError(
        "mcr_race_viewer not found; build the dev preset first "
        "(cmake --preset dev && cmake --build --preset dev)"
    )


def headless_environment() -> dict[str, str]:
    """Environment in which the viewer cannot reach the caller's desktop.

    The caller's display and SDL driver choices are dropped, not defaulted:
    an inherited SDL_VIDEODRIVER=x11 with a desktop DISPLAY opened windows on
    the user's screen.
    """
    env = dict(os.environ)
    for name in ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET", "XAUTHORITY",
                 "SDL_VIDEO_DRIVER"):
        env.pop(name, None)
    env["SDL_VIDEODRIVER"] = env["SDL_VIDEO_DRIVER"] = "offscreen"
    env.setdefault("MCR_AUDIO", "0")
    env.setdefault("LIBGL_ALWAYS_SOFTWARE", "1")
    return env


def _has_cli_flag(help_text: str, flag: str) -> bool:
    return bool(re.search(rf"(?<![\w-]){re.escape(flag)}(?![\w-])", help_text))


def probe_native_capabilities(viewer_path: Path) -> NativeCapabilities:
    res = subprocess.run(
        [str(viewer_path), "--help"],
        env=headless_environment(),
        text=True,
        capture_output=True,
        check=False,
        timeout=10,
    )
    help_text = res.stdout + "\n" + res.stderr
    return NativeCapabilities(
        viewer_path=viewer_path,
        supports_drive_replay=_has_cli_flag(help_text, "--drive-replay"),
        supports_original_drive_replay=_has_cli_flag(help_text, "--original-drive-replay"),
        supports_legacy_drive_replay=_has_cli_flag(help_text, "--legacy-drive-replay"),
        supports_diagnostic_trace=_has_cli_flag(help_text, "--drive-diagnostic-trace"),
        supports_drive_capture_at=_has_cli_flag(help_text, "--drive-capture-at"),
    )


_RAW_CONTROL_CELL_RE = re.compile(rb",([\x00-\x1f])(?=,)")


def _read_sanitized_csv_lines(path: Path) -> list[str]:
    # MCR-10's write_telemetry streams uint8_t grip_state without casting, which writes
    # raw 0x00/0x01 bytes between commas (",<byte>,"); normalize them before csv.DictReader.
    raw = path.read_bytes()
    sanitized = _RAW_CONTROL_CELL_RE.sub(
        lambda m: f",{m.group(1)[0]}".encode("ascii"),
        raw,
    )
    return sanitized.decode("utf-8", errors="replace").splitlines()


def load_native_diagnostic_csv_with_schema(path: Path) -> tuple[str, list[NativeTickRecord]]:
    records: list[NativeTickRecord] = []
    lines = _read_sanitized_csv_lines(path)
    reader = csv.DictReader(lines)
    if not reader.fieldnames:
        raise ValueError(f"Diagnostic CSV {path} is empty or missing header columns")
    fields = set(reader.fieldnames)
    if {"tick", "input_steering", "input_throttle", "pos_x", "pos_y", "yaw", "speed"}.issubset(fields):
        schema = "original_vehicle_state"
        for row in reader:
            records.append(
                NativeTickRecord(
                    tick=int(row["tick"]),
                    map_x_units=float(row["pos_x"]),
                    map_y_units=float(row["pos_y"]),
                    heading_radians=float(row["yaw"]),
                    steering_angle_radians=0.0,
                    forward_speed_units_per_second=float(row["speed"]),
                    pos_z=float(row.get("pos_z", 0.0)),
                    vel_x=float(row.get("vel_x", 0.0)),
                    vel_y=float(row.get("vel_y", 0.0)),
                    vel_z=float(row.get("vel_z", 0.0)),
                    pitch=float(row.get("pitch", 0.0)),
                    roll=float(row.get("roll", 0.0)),
                    input_steering=float(row["input_steering"]),
                    input_throttle=float(row["input_throttle"]),
                    grip=int(row.get("grip", 1)),
                    contact=int(row.get("contact", 2)),
                    face_id=int(row.get("face_id", -1)),
                    surface_index=int(row.get("surface_index", 0)),
                    barrier_collision=int(row.get("barrier_collision", 0)),
                    skid_segments=int(row.get("skid_segments", 0)),
                    health=int(row.get("health", 80)),
                    max_health=int(row.get("max_health", 80)),
                    layer=int(row.get("layer", 0)),
                    car_active=int(row.get("car_active", 1)),
                    respawn_timer=int(row.get("respawn_timer", 0)),
                    booster_timer=int(row.get("booster_timer", 0)),
                    oil_spin_active=int(row.get("oil_spin_active", 0)),
                    push_ticks=int(row.get("push_ticks", 0)),
                )
            )
    elif {
        "tick",
        "map_x_units",
        "map_y_units",
        "heading_radians",
        "steering_angle_radians",
        "forward_speed_units_per_second",
    }.issubset(fields):
        schema = "mcr09_vehicle_state"
        for row in reader:
            records.append(
                NativeTickRecord(
                    tick=int(row["tick"]),
                    map_x_units=float(row["map_x_units"]),
                    map_y_units=float(row["map_y_units"]),
                    heading_radians=float(row["heading_radians"]),
                    steering_angle_radians=float(row["steering_angle_radians"]),
                    forward_speed_units_per_second=float(
                        row["forward_speed_units_per_second"]
                    ),
                )
            )
    else:
        raise ValueError(
            f"Unrecognized diagnostic CSV header in {path}: {reader.fieldnames}"
        )
    return schema, records


def load_native_diagnostic_csv(path: Path) -> list[NativeTickRecord]:
    _, records = load_native_diagnostic_csv_with_schema(path)
    return records


def _trim_replay_to_steps(replay_text: str, step_count: int) -> str:
    """Return a valid MCR-ORIGINAL-REPLAY or MCRTRACE v2 script truncated to step_count."""
    fmt = detect_replay_format(replay_text)
    out_lines: list[str] = []
    if fmt == "original_replay":
        for raw in replay_text.splitlines():
            line = raw.strip()
            if not line:
                continue
            parts = line.split()
            tag = parts[0]
            if tag == "start" and len(parts) == 4:
                out_lines.append(f"start {parts[1]} {parts[2]} {step_count}")
            elif tag == "input" and len(parts) >= 2:
                if int(parts[1]) < step_count:
                    out_lines.append(line)
            elif tag in ("reset", "checkpoint") and len(parts) >= 2:
                if int(parts[1]) <= step_count:
                    out_lines.append(line)
            else:
                out_lines.append(line)
        return "\n".join(out_lines) + "\n"

    for line in replay_text.splitlines():
        if line.startswith("STEP,"):
            parts = line.split(",")
            out_lines.append(f"STEP,{parts[1]},{step_count}")
        elif line.startswith("INPUT,") or line.startswith("RESET,"):
            parts = line.split(",")
            tick = int(parts[1])
            if tick < step_count:
                out_lines.append(line)
        elif line.startswith("CHECKPOINT,"):
            parts = line.split(",")
            tick = int(parts[1])
            if tick <= step_count:
                out_lines.append(line)
        elif line:
            out_lines.append(line)
    return "\n".join(out_lines) + "\n"


_trim_mcrtrace_to_steps = _trim_replay_to_steps


_CAPTURE_LINE_RE = re.compile(
    r"^drive_capture=target_tick=(\d+)\s+actual_tick=(\d+)\s+path=(.+)$"
)


def _select_native_backend(caps: NativeCapabilities, backend: str) -> str:
    if backend not in ("auto", "original", "mcr09"):
        raise ValueError(f"Unsupported native backend '{backend}'; expected auto|original|mcr09")
    if backend == "original":
        if not caps.supports_original_drive_replay:
            raise RuntimeError(
                f"{caps.viewer_path} does not support --original-drive-replay (MCR-10)"
            )
        return "original"
    if backend == "mcr09":
        if not (caps.supports_legacy_drive_replay or caps.supports_drive_replay):
            raise RuntimeError(
                f"{caps.viewer_path} supports neither --legacy-drive-replay nor --drive-replay"
            )
        return "mcr09"
    if caps.supports_original_drive_replay:
        return "original"
    if caps.supports_legacy_drive_replay or caps.supports_drive_replay:
        return "mcr09"
    raise RuntimeError(
        f"{caps.viewer_path} supports neither --original-drive-replay nor --drive-replay"
    )


def _prepare_effective_replay(
    mcrtrace_path: Path,
    out_dir: Path,
    *,
    selected_backend: str,
    effective_dat: Path,
    course: int,
    model: int,
    variant: int,
) -> Path:
    text = mcrtrace_path.read_text(encoding="utf-8")
    fmt = detect_replay_format(text)
    if fmt == "unknown":
        raise ValueError(f"Unsupported replay script format in {mcrtrace_path}")

    if selected_backend == "original":
        if fmt == "original_replay":
            parsed = parse_original_replay_header(text)
            expected_res = resolve_vehicle_resource_id(model, variant)
            variant_idx = 0 if variant == -1 else variant
            state_info_cache, expected_digest = compute_original_initial_state_and_digest(
                effective_dat, course, model, variant
            )
            expected_params = compute_original_vehicle_parameters(
                model,
                collision=(state_info_cache["collision_radius"],
                           state_info_cache["collision_aspect"],
                           state_info_cache["wheel_radius"]),
            )
            params_line = next(
                (ln.split() for ln in text.splitlines() if ln.startswith("params ")), []
            )
            params_current = (
                len(params_line) == 17
                and abs(float(params_line[12]) - expected_params["wheel_radius"]) < 1e-7
                and abs(float(params_line[13]) - expected_params["bounding_radius"]) < 1e-7
                and abs(float(params_line[14]) - expected_params["aspect_scale"]) < 1e-7
            )
            if (
                params_current
                and parsed["context"] == (course, expected_res, model, variant_idx)
                and parsed["initial_state_digest_hex"] == f"{expected_digest:x}"
            ):
                return mcrtrace_path
            effective = out_dir / "effective_original_replay.mcrtrace"
            effective.write_text(
                _recontext_original_replay(
                    text,
                    dat_source=effective_dat,
                    course=course,
                    model=model,
                    variant=variant,
                ),
                encoding="utf-8",
            )
            return effective

        effective = out_dir / "effective_original_replay.mcrtrace"
        effective.write_text(
            mcrtrace_to_original_replay(
                text,
                dat_source=effective_dat,
                course=course,
                model=model,
                variant=variant,
            ),
            encoding="utf-8",
        )
        return effective

    if fmt == "mcrtrace_v2":
        return mcrtrace_path

    effective = out_dir / "effective_legacy_replay.mcrtrace"
    effective.write_text(original_replay_to_mcrtrace(text), encoding="utf-8")
    return effective


def _run_viewer_cmd(
    bin_path: Path,
    *,
    effective_dat: Path,
    mcrtrace_path: Path,
    caps: NativeCapabilities,
    selected_backend: str,
    forced_mcr09: bool,
    course: int,
    model: int,
    variant: int,
    csv_path: Path | None,
    capture_pairs: list[tuple[int, Path]],
    viewer_size: tuple[int, int] = (640, 460),
    extra_viewer_args: Iterable[str] = (),
) -> tuple[str, str, str, str, dict[int, tuple[int, Path]]]:
    cmd = [
        str(bin_path),
        "--dat",
        str(effective_dat),
        "--size",
        str(viewer_size[0]),
        str(viewer_size[1]),
    ]
    cmd.extend(str(a) for a in extra_viewer_args)
    note = ""
    if selected_backend == "original":
        mode = "original-drive-replay"
        cmd.extend([
            "--drive",
            "--course", str(course),
            "--model", str(model),
            "--variant", str(variant),
            "--original-drive-replay", str(mcrtrace_path),
        ])
    elif caps.supports_legacy_drive_replay:
        mode = "mcr10-legacy-drive-replay"
        notes: list[str] = []
        if forced_mcr09:
            notes.append("Forced MCR-09 legacy backend via --native-backend mcr09.")
        if (course, model, variant) != (0, 2, 8):
            notes.append(
                f"Legacy v2 drive runs canonical A1 (0, 2, 8) while Original ran ({course}, {model}, {variant})."
            )
        note = " ".join(notes)
        cmd.extend([
            "--legacy-drive",
            "--course", "0",
            "--model", "2",
            "--variant", "8",
            "--legacy-drive-replay", str(mcrtrace_path),
        ])
    else:
        mode = "mcr09-drive-replay"
        if (course, model, variant) != (0, 2, 8):
            note = (
                f"MCR-09 --drive supports only canonical A1 (course=0, model=2, variant=8); "
                f"running native baseline on A1 while Original ran course={course}, model={model}, variant={variant}."
            )
        cmd.extend([
            "--drive",
            "--course", "0",
            "--model", "2",
            "--variant", "8",
            "--drive-replay", str(mcrtrace_path),
        ])

    if csv_path is not None and caps.supports_diagnostic_trace:
        cmd.extend(["--drive-diagnostic-trace", str(csv_path)])

    if caps.supports_drive_capture_at:
        for tick, cap_path in capture_pairs:
            cmd.extend(["--drive-capture-at", str(tick), str(cap_path)])

    env = headless_environment()
    res = subprocess.run(
        cmd,
        cwd=str(REPO_ROOT),
        env=env,
        text=True,
        capture_output=True,
        timeout=120,
        check=False,
    )
    if res.returncode != 0 and "OpenGL support" in res.stderr and shutil.which("xvfb-run"):
        # Only xvfb-run's private display is left to connect to.
        env["SDL_VIDEODRIVER"] = env["SDL_VIDEO_DRIVER"] = "x11"
        res = subprocess.run(
            ["xvfb-run", "-a", *cmd],
            cwd=str(REPO_ROOT),
            env=env,
            text=True,
            capture_output=True,
            timeout=120,
            check=False,
        )
    if res.returncode != 0:
        raise RuntimeError(
            f"Native viewer failed (exit={res.returncode}): {res.stderr.strip()}"
        )
    actuals: dict[int, tuple[int, Path]] = {}
    for line in res.stdout.splitlines():
        m = _CAPTURE_LINE_RE.match(line.strip())
        if m:
            actuals[int(m.group(1))] = (int(m.group(2)), Path(m.group(3)))
    return mode, note, res.stdout, res.stderr, actuals


def run_native_replay(
    mcrtrace_path: Path,
    out_dir: Path,
    *,
    course: int = 0,
    model: int = 2,
    variant: int = 8,
    capture_ticks: Iterable[int] = (),
    viewer_path: Path | None = None,
    dat_path: Path | None = None,
    backend: str = "auto",
    viewer_size: tuple[int, int] = (640, 460),
    extra_viewer_args: Iterable[str] = (),
) -> NativeRunResult:
    bin_path = discover_native_viewer(viewer_path)
    caps = probe_native_capabilities(bin_path)
    selected_backend = _select_native_backend(caps, backend)
    out_dir.mkdir(parents=True, exist_ok=True)
    frames_dir = out_dir / "frames"
    frames_dir.mkdir(parents=True, exist_ok=True)
    csv_path = out_dir / "native_diagnostic.csv"

    effective_dat = dat_path or (REPO_ROOT / "extracted" / "asphalt-duell" / "datfile.dat")
    if not effective_dat.is_file():
        raise FileNotFoundError(
            f"Canonical datfile.dat required for native viewer not found at {effective_dat}"
        )

    effective_trace_path = _prepare_effective_replay(
        mcrtrace_path,
        out_dir,
        selected_backend=selected_backend,
        effective_dat=effective_dat,
        course=course,
        model=model,
        variant=variant,
    )

    wanted_ticks = sorted(set(t for t in (int(x) for x in capture_ticks) if t >= 1))
    capture_pairs = [(t, frames_dir / f"native_{t:06d}.ppm") for t in wanted_ticks]

    t0 = time.monotonic()
    mode, note, stdout, stderr, actuals = _run_viewer_cmd(
        bin_path,
        effective_dat=effective_dat,
        mcrtrace_path=effective_trace_path,
        caps=caps,
        selected_backend=selected_backend,
        forced_mcr09=(backend == "mcr09"),
        course=course,
        model=model,
        variant=variant,
        csv_path=csv_path,
        capture_pairs=capture_pairs,
        viewer_size=viewer_size,
        extra_viewer_args=extra_viewer_args,
    )

    # Native trace_paced steps up to 30 ticks per render frame; for any requested
    # capture_tick where actual_tick jumped past target_tick, run a trimmed exact-step replay.
    effective_trace_text = effective_trace_path.read_text(encoding="utf-8")
    for target_tick, cap_path in capture_pairs:
        got = actuals.get(target_tick)
        if got is not None and got[0] == target_tick and cap_path.is_file():
            continue
        trimmed_path = out_dir / f"trimmed_{target_tick:06d}.mcrtrace"
        trimmed_path.write_text(
            _trim_replay_to_steps(effective_trace_text, target_tick), encoding="utf-8"
        )
        _run_viewer_cmd(
            bin_path,
            effective_dat=effective_dat,
            mcrtrace_path=trimmed_path,
            caps=caps,
            selected_backend=selected_backend,
            forced_mcr09=(backend == "mcr09"),
            course=course,
            model=model,
            variant=variant,
            csv_path=None,
            capture_pairs=[(target_tick, cap_path)],
            viewer_size=viewer_size,
            extra_viewer_args=extra_viewer_args,
        )

    duration_s = time.monotonic() - t0
    (out_dir / "native_stdout.log").write_text(stdout, encoding="utf-8")
    (out_dir / "native_stderr.log").write_text(stderr, encoding="utf-8")

    schema, records = (
        load_native_diagnostic_csv_with_schema(csv_path)
        if csv_path.is_file()
        else ("unknown", [])
    )
    existing_captures = {t: p for t, p in capture_pairs if p.is_file()}
    return NativeRunResult(
        mode=mode,
        schema=schema,
        viewer_path=bin_path,
        mcrtrace_path=effective_trace_path,
        diagnostic_csv_path=csv_path,
        captures=existing_captures,
        records=records,
        duration_s=duration_s,
        note=note,
    )
