#!/usr/bin/env python3
"""Compare preserved original A1 starts with the native slot-1 initializer.

This bounded native-only check launches the viewer under Xvfb, reads its
``drive_start`` diagnostic for model rows 0-2, and compares it with the
initialized tick-0 sample in the corresponding preserved original trace. The
original captures do not record vehicle variant/resource, so a match is
numeric corroboration for the slot-1 candidate, not proof of the all-course
slot-selection rule.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
EXPECTED_EXE_SHA256 = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
EXPECTED_DAT_SHA256 = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
CAPTURES = {
    0: "mcr10_telemetry_flash2_row0_micro.json",
    1: "mcr10_telemetry_comparison_row1_row1.json",
    2: "mcr10_telemetry_baseline_row2.json",
}
START_RE = re.compile(
    r"drive_start=course_resource=(?P<course>\d+)"
    r"\s+model_resource=(?P<resource>\d+)"
    r"\s+slot=(?P<slot>\d+)"
    r"\s+slot_selection=(?P<selection>\S+)"
    r"\s+position=(?P<x>[-+0-9.eE]+),(?P<y>[-+0-9.eE]+),(?P<z>[-+0-9.eE]+)"
    r"\s+yaw=(?P<yaw>[-+0-9.eE]+)"
)


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def initialized_tick_zero(capture: Path, expected_row: int) -> tuple[dict, int]:
    data = json.loads(capture.read_text(encoding="utf-8"))
    if data.get("model_row") != expected_row:
        raise ValueError(
            f"{capture.name}: expected model_row={expected_row}, "
            f"found {data.get('model_row')!r}"
        )
    if data.get("course") not in (None, 0):
        raise ValueError(f"{capture.name}: expected the A1/resource-0 trace")
    for index, sample in enumerate(data.get("samples", [])):
        xyz = (sample.get("pos_x"), sample.get("pos_y"), sample.get("pos_z"))
        if sample.get("tick") == 0 and any(value not in (None, 0) for value in xyz):
            return sample, index
    raise ValueError(f"{capture.name}: no initialized nonzero tick-0 sample")


def parse_native_start(output: str, model_row: int) -> tuple[re.Match[str], str]:
    for line in output.splitlines():
        match = START_RE.search(line)
        if match:
            if match.group("course") != "0":
                raise ValueError(f"model {model_row}: viewer selected course {match.group('course')}")
            if match.group("slot") != "1":
                raise ValueError(f"model {model_row}: viewer did not use slot 1")
            if match.group("selection") != "unverified-c2-fit-candidate":
                raise ValueError(
                    f"model {model_row}: unexpected slot-selection marker "
                    f"{match.group('selection')!r}"
                )
            return match, line
    raise ValueError(f"model {model_row}: native viewer emitted no drive_start line")


def float32(value: float) -> float:
    return struct.unpack("<f", struct.pack("<f", value))[0]


def run_case(
    model_row: int,
    viewer: Path,
    dat: Path,
    exe: Path,
    capture: Path,
    xvfb_run: str,
    timeout_bin: str,
    timeout_seconds: float,
    log_dir: Path | None,
) -> dict:
    command = [
        timeout_bin,
        "--signal=INT",
        "--kill-after=2s",
        f"{timeout_seconds:g}s",
        xvfb_run,
        "-a",
        "stdbuf",
        "-o0",
        str(viewer),
        "--dat",
        str(dat),
        "--exe",
        str(exe),
        "--course",
        "0",
        "--drive",
        "--model",
        str(model_row),
        "--variant",
        "0",
        "--size",
        "640",
        "460",
    ]
    process = subprocess.run(
        command,
        cwd=REPO,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        timeout=timeout_seconds + 15,
        check=False,
    )
    if process.returncode not in (0, 124):
        raise RuntimeError(
            f"native model {model_row} exited {process.returncode}:\n{process.stdout}"
        )
    if log_dir is not None:
        log_dir.mkdir(parents=True, exist_ok=True)
        (log_dir / f"model-{model_row}-variant-0.log").write_text(
            process.stdout, encoding="utf-8"
        )

    native, native_line = parse_native_start(process.stdout, model_row)
    original, sample_index = initialized_tick_zero(capture, model_row)
    original_xyz = [float(original[f"pos_{axis}"]) for axis in "xyz"]
    native_text_xyz = [native.group(axis) for axis in "xyz"]
    original_print_xyz = [format(value, ".9g") for value in original_xyz]
    position_print_match = native_text_xyz == original_print_xyz
    position_error = [
        abs(float(text_value) - original_value)
        for text_value, original_value in zip(native_text_xyz, original_xyz)
    ]

    original_heading = float(original["heading_rad"])
    native_yaw_text = native.group("yaw")
    original_float32_yaw_text = format(float32(original_heading), ".9g")
    yaw_float32_match = native_yaw_text == original_float32_yaw_text
    result = {
        "model_row": model_row,
        "capture": str(capture.relative_to(REPO)),
        "original_sample_index": sample_index,
        "original_tick": original["tick"],
        "original_vehicle_variant": None,
        "native_vehicle_variant": 0,
        "native_model_resource": int(native.group("resource")),
        "native_slot": int(native.group("slot")),
        "original_xyz": original_xyz,
        "native_xyz_printed_9g": native_text_xyz,
        "position_max_absolute_error": max(position_error),
        "position_print_match": position_print_match,
        "original_heading": original_heading,
        "original_heading_float32_9g": original_float32_yaw_text,
        "native_yaw_printed_9g": native_yaw_text,
        "yaw_float32_match": yaw_float32_match,
        "native_start_line": native_line,
        "status": "PASS" if position_print_match and yaw_float32_match else "FAIL",
    }
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--viewer", type=Path, default=REPO / "build/dev/mcr_race_viewer")
    parser.add_argument("--exe", type=Path, default=REPO / "original/asphalt-duell/AsphaltDuell.exe")
    parser.add_argument("--dat", type=Path, default=REPO / "extracted/asphalt-duell/datfile.dat")
    parser.add_argument("--telemetry-dir", type=Path, default=REPO / "analysis/raw")
    parser.add_argument("--timeout-seconds", type=float, default=8.0)
    parser.add_argument("--log-dir", type=Path)
    parser.add_argument("--output-json", type=Path)
    args = parser.parse_args()

    viewer, exe, dat = (path.resolve() for path in (args.viewer, args.exe, args.dat))
    if not viewer.is_file():
        parser.error(f"native viewer not found: {viewer}")
    if sha256(exe) != EXPECTED_EXE_SHA256:
        parser.error("local AsphaltDuell.exe does not match the pinned reference hash")
    if sha256(dat) != EXPECTED_DAT_SHA256:
        parser.error("local datfile.dat does not match the pinned reference hash")
    xvfb_run = shutil.which("xvfb-run")
    timeout_bin = shutil.which("timeout")
    if not xvfb_run or not timeout_bin:
        parser.error("this comparison requires xvfb-run and timeout")
    if args.timeout_seconds <= 0:
        parser.error("--timeout-seconds must be positive")

    results = []
    for model_row, filename in CAPTURES.items():
        capture = (args.telemetry_dir / filename).resolve()
        results.append(
            run_case(
                model_row,
                viewer,
                dat,
                exe,
                capture,
                xvfb_run,
                timeout_bin,
                args.timeout_seconds,
                args.log_dir.resolve() if args.log_dir else None,
            )
        )

    report = {
        "reference": {
            "exe_sha256": EXPECTED_EXE_SHA256,
            "dat_sha256": EXPECTED_DAT_SHA256,
        },
        "scenario": "A1/resource-0 idle tick-0; native slot 1, variant 0",
        "original_vehicle_variant_recorded": False,
        "scope": "numeric start-state corroboration only; no course-wide selection claim",
        "results": results,
        "status": "PASS" if all(row["status"] == "PASS" for row in results) else "FAIL",
    }
    serialized = json.dumps(report, indent=2) + "\n"
    if args.output_json:
        output = args.output_json.resolve()
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(serialized, encoding="utf-8")
    print(serialized, end="")
    return 0 if report["status"] == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
