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


@dataclasses.dataclass(slots=True)
class NativeRunResult:
    mode: str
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


def probe_native_capabilities(viewer_path: Path) -> NativeCapabilities:
    res = subprocess.run(
        [str(viewer_path), "--help"],
        text=True,
        capture_output=True,
        check=False,
        timeout=10,
    )
    help_text = res.stdout + "\n" + res.stderr
    return NativeCapabilities(
        viewer_path=viewer_path,
        supports_drive_replay="--drive-replay" in help_text,
        supports_original_drive_replay="--original-drive-replay" in help_text,
        supports_diagnostic_trace="--drive-diagnostic-trace" in help_text,
        supports_drive_capture_at="--drive-capture-at" in help_text,
    )


def load_native_diagnostic_csv(path: Path) -> list[NativeTickRecord]:
    records: list[NativeTickRecord] = []
    with path.open("r", encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f)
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
    return records


def _trim_mcrtrace_to_steps(mcrtrace_text: str, step_count: int) -> str:
    """Return a valid MCRTRACE script truncated to exact target step_count."""
    out_lines: list[str] = []
    for line in mcrtrace_text.splitlines():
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


_CAPTURE_LINE_RE = re.compile(
    r"^drive_capture=target_tick=(\d+)\s+actual_tick=(\d+)\s+path=(.+)$"
)


def _run_viewer_cmd(
    bin_path: Path,
    *,
    effective_dat: Path,
    mcrtrace_path: Path,
    caps: NativeCapabilities,
    course: int,
    model: int,
    variant: int,
    csv_path: Path | None,
    capture_pairs: list[tuple[int, Path]],
) -> tuple[str, str, str, str, dict[int, tuple[int, Path]]]:
    cmd = [
        str(bin_path),
        "--dat",
        str(effective_dat),
        "--size",
        "640",
        "460",
        "--drive",
    ]
    note = ""
    if caps.supports_original_drive_replay:
        mode = "original-drive-replay"
        cmd.extend([
            "--course", str(course),
            "--model", str(model),
            "--variant", str(variant),
            "--original-drive-replay", str(mcrtrace_path),
        ])
    elif caps.supports_drive_replay:
        mode = "mcr09-drive-replay"
        if (course, model, variant) != (0, 2, 8):
            note = (
                f"MCR-09 --drive supports only canonical A1 (course=0, model=2, variant=8); "
                f"running native baseline on A1 while Original ran course={course}, model={model}, variant={variant}."
            )
        cmd.extend([
            "--course", "0",
            "--model", "2",
            "--variant", "8",
            "--drive-replay", str(mcrtrace_path),
        ])
    else:
        raise RuntimeError(
            f"{bin_path} supports neither --drive-replay nor --original-drive-replay"
        )

    if csv_path is not None and caps.supports_diagnostic_trace:
        cmd.extend(["--drive-diagnostic-trace", str(csv_path)])

    if caps.supports_drive_capture_at:
        for tick, cap_path in capture_pairs:
            cmd.extend(["--drive-capture-at", str(tick), str(cap_path)])

    env = dict(os.environ)
    env.setdefault("SDL_VIDEODRIVER", "offscreen")
    env.setdefault("LIBGL_ALWAYS_SOFTWARE", "1")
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
        env.pop("SDL_VIDEODRIVER", None)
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
    variant: int = 0,
    capture_ticks: Iterable[int] = (),
    viewer_path: Path | None = None,
    dat_path: Path | None = None,
) -> NativeRunResult:
    bin_path = discover_native_viewer(viewer_path)
    caps = probe_native_capabilities(bin_path)
    out_dir.mkdir(parents=True, exist_ok=True)
    frames_dir = out_dir / "frames"
    frames_dir.mkdir(parents=True, exist_ok=True)
    csv_path = out_dir / "native_diagnostic.csv"

    effective_dat = dat_path or (REPO_ROOT / "extracted" / "asphalt-duell" / "datfile.dat")
    if not effective_dat.is_file():
        raise FileNotFoundError(
            f"Canonical datfile.dat required for native viewer not found at {effective_dat}"
        )

    wanted_ticks = sorted(set(t for t in (int(x) for x in capture_ticks) if t >= 1))
    capture_pairs = [(t, frames_dir / f"native_{t:06d}.ppm") for t in wanted_ticks]

    t0 = time.monotonic()
    mode, note, stdout, stderr, actuals = _run_viewer_cmd(
        bin_path,
        effective_dat=effective_dat,
        mcrtrace_path=mcrtrace_path,
        caps=caps,
        course=course,
        model=model,
        variant=variant,
        csv_path=csv_path,
        capture_pairs=capture_pairs,
    )

    # Native trace_paced steps up to 30 ticks per render frame; for any requested
    # capture_tick where actual_tick jumped past target_tick, run a trimmed exact-step replay.
    trace_text = mcrtrace_path.read_text(encoding="utf-8")
    for target_tick, cap_path in capture_pairs:
        got = actuals.get(target_tick)
        if got is not None and got[0] == target_tick and cap_path.is_file():
            continue
        trimmed_path = out_dir / f"trimmed_{target_tick:06d}.mcrtrace"
        trimmed_path.write_text(
            _trim_mcrtrace_to_steps(trace_text, target_tick), encoding="utf-8"
        )
        _run_viewer_cmd(
            bin_path,
            effective_dat=effective_dat,
            mcrtrace_path=trimmed_path,
            caps=caps,
            course=course,
            model=model,
            variant=variant,
            csv_path=None,
            capture_pairs=[(target_tick, cap_path)],
        )

    duration_s = time.monotonic() - t0
    (out_dir / "native_stdout.log").write_text(stdout, encoding="utf-8")
    (out_dir / "native_stderr.log").write_text(stderr, encoding="utf-8")

    records = load_native_diagnostic_csv(csv_path) if csv_path.is_file() else []
    existing_captures = {t: p for t, p in capture_pairs if p.is_file()}
    return NativeRunResult(
        mode=mode,
        viewer_path=bin_path,
        mcrtrace_path=mcrtrace_path,
        diagnostic_csv_path=csv_path,
        captures=existing_captures,
        records=records,
        duration_s=duration_s,
        note=note,
    )
