#!/usr/bin/env python3
"""Compare row-run visibility samples from matched gated and no-input races."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
from typing import Any


EXPECTED_EXE_SHA256 = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
EXPECTED_DAT_SHA256 = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def read_report(run_dir: Path) -> tuple[dict[str, Any], str, str]:
    report_path = run_dir / "runtime-race-renderer-visibility-probe.json"
    hashes_path = run_dir / "hash-checks.txt"
    if not report_path.is_file() or not hashes_path.is_file():
        raise SystemExit(f"missing report or hash checks under {run_dir}")
    hash_text = hashes_path.read_text(encoding="utf-8")
    if EXPECTED_EXE_SHA256 not in hash_text or EXPECTED_DAT_SHA256 not in hash_text:
        raise SystemExit(f"canonical EXE/DAT hashes are not verified under {run_dir}")
    return (
        json.loads(report_path.read_text(encoding="utf-8")),
        sha256(report_path.read_bytes()),
        sha256(hashes_path.read_bytes()),
    )


def renderer_at(capture: dict[str, Any], run_dir: Path) -> dict[str, Any]:
    second = capture.get("second")
    screenshot = run_dir / f"picker-{second}s.ppm"
    if not screenshot.is_file():
        raise SystemExit(f"missing scheduled screenshot {screenshot}")
    if sha256(screenshot.read_bytes()) != capture.get("screenshot_sha256"):
        raise SystemExit(f"screenshot hash does not match report: {screenshot}")
    renderers = capture.get("renderers")
    if not isinstance(renderers, list) or len(renderers) != 1:
        raise SystemExit(
            f"expected one sampled selected renderer at second {second}, "
            f"found {len(renderers) if isinstance(renderers, list) else 'invalid data'}"
        )
    return renderers[0]


def timeline_by_second(report: dict[str, Any], key: str) -> dict[int, dict[str, Any]]:
    timeline = report.get(key)
    if not isinstance(timeline, list):
        raise SystemExit(f"runtime report has no {key} timeline")
    result = {}
    for capture in timeline:
        second = capture.get("second")
        if isinstance(second, bool) or not isinstance(second, int):
            raise SystemExit(f"invalid capture second in {key}")
        if second in result:
            raise SystemExit(f"duplicate second {second} in {key}")
        result[second] = capture
    return result


def visibility_snapshot(
    capture: dict[str, Any], run_dir: Path
) -> dict[str, Any]:
    renderer = renderer_at(capture, run_dir)
    geometry = renderer.get("vertex_geometry_comparison") or {}
    material = renderer.get("material_match") or {}
    visibility = renderer.get("row_run_summary") or {}
    map_object = (
        (renderer.get("visibility_map_call") or {})
        .get("visibility_map_object")
        or {}
    )
    grid = map_object.get("grid_summary") or {}
    return {
        "source_resource_id": geometry.get("source_resource_id"),
        "exact_variant_matches_within_row": material.get(
            "exact_variant_matches_all_textures"
        ),
        "renderer_mode": renderer.get("renderer_mode_field_0x174"),
        "visibility_mask": renderer.get("visibility_mask"),
        "declared_rows": visibility.get("declared_rows"),
        "total_runs": visibility.get("total_runs"),
        "flag_frequencies": visibility.get("flag_frequencies"),
        "suppressed_runs_by_mask_overlap": visibility.get("suppressed_runs"),
        "live_grid_sha256": grid.get("sha256"),
        "dat_grid_candidates": grid.get("decoded_dat_candidate_comparisons"),
        "screenshot_sha256": capture.get("screenshot_sha256"),
        "renderer_address": renderer.get("renderer_address"),
    }


def validate_gated_input(report: dict[str, Any]) -> str:
    controlled = report.get("controlled_input")
    if not isinstance(controlled, dict):
        raise SystemExit("input run has no controlled-input record")
    gate_logs = controlled.get("race_start_gate_logs") or []
    gate_text = "\n".join(item.get("text", "") for item in gate_logs)
    helper_text = controlled.get("sendinput_helper_log") or ""
    if "race-start gate saw" not in gate_text:
        raise SystemExit("input run has no successful race-start gate log")
    if "key-down=1 key-up=1" not in helper_text:
        raise SystemExit("input run has no successful Win32 key-down/up log")
    return gate_text


def validate_no_input_control(report: dict[str, Any]) -> None:
    if report.get("controlled_input") is not None:
        raise SystemExit("control run unexpectedly records controlled input")
    gate = report.get("active_race_clock_gate") or {}
    if gate.get("passed") is not True:
        raise SystemExit("control run did not pass its active HUD-clock gate")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input-run", required=True, type=Path)
    parser.add_argument("--control-run", required=True, type=Path)
    parser.add_argument("--seconds", nargs="+", type=int)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()

    input_dir = args.input_run.resolve()
    control_dir = args.control_run.resolve()
    input_report, input_report_sha, input_hashes_sha = read_report(input_dir)
    control_report, control_report_sha, control_hashes_sha = read_report(control_dir)
    gate_text = validate_gated_input(input_report)
    validate_no_input_control(control_report)

    identity_keys = (
        "course_choice",
        "model_row",
        "model_dat_ids_by_variant",
        "canonical_dat_sha256",
    )
    mismatches = {
        key: [input_report.get(key), control_report.get(key)]
        for key in identity_keys
        if input_report.get(key) != control_report.get(key)
    }
    if mismatches:
        raise SystemExit(f"input/control identity mismatch: {json.dumps(mismatches, sort_keys=True)}")
    if input_report.get("course_choice") != "second-next":
        raise SystemExit("visibility timeline comparison requires second-next course")

    input_timeline = timeline_by_second(input_report, "drive_timeline")
    control_timeline = timeline_by_second(control_report, "visibility_timeline")
    seconds = args.seconds or sorted(set(input_timeline) & set(control_timeline))
    if not seconds:
        raise SystemExit("input and control runs have no common capture seconds")
    missing = {
        "input": [second for second in seconds if second not in input_timeline],
        "control": [second for second in seconds if second not in control_timeline],
    }
    if missing["input"] or missing["control"]:
        raise SystemExit(f"missing requested timeline captures: {json.dumps(missing)}")

    samples = []
    for second in seconds:
        input_snapshot = visibility_snapshot(input_timeline[second], input_dir)
        control_snapshot = visibility_snapshot(control_timeline[second], control_dir)
        differences = {
            "total_runs": (
                input_snapshot["total_runs"] - control_snapshot["total_runs"]
                if isinstance(input_snapshot["total_runs"], int)
                and isinstance(control_snapshot["total_runs"], int)
                else None
            ),
            "flag_frequencies": {
                str(flag): int((input_snapshot["flag_frequencies"] or {}).get(str(flag), 0))
                - int((control_snapshot["flag_frequencies"] or {}).get(str(flag), 0))
                for flag in sorted(
                    set(input_snapshot["flag_frequencies"] or {})
                    | set(control_snapshot["flag_frequencies"] or {}),
                    key=int,
                )
            },
            "suppressed_runs_by_mask_overlap": (
                input_snapshot["suppressed_runs_by_mask_overlap"]
                - control_snapshot["suppressed_runs_by_mask_overlap"]
                if isinstance(input_snapshot["suppressed_runs_by_mask_overlap"], int)
                and isinstance(control_snapshot["suppressed_runs_by_mask_overlap"], int)
                else None
            ),
        }
        samples.append(
            {
                "runner_second": second,
                "same_live_grid": (
                    input_snapshot["live_grid_sha256"]
                    == control_snapshot["live_grid_sha256"]
                ),
                "same_renderer_resource": (
                    input_snapshot["source_resource_id"]
                    == control_snapshot["source_resource_id"]
                ),
                "same_variant_within_row": (
                    input_snapshot["exact_variant_matches_within_row"]
                    == control_snapshot["exact_variant_matches_within_row"]
                ),
                "input": input_snapshot,
                "control": control_snapshot,
                "input_minus_control": differences,
            }
        )

    output = {
        "schema": "mcr06-race-visibility-timeline-comparison.v1",
        "comparison_scope": (
            "same runner-second renderer-memory snapshots from a gated Win32-Up "
            "run and an active-clock-gated no-driving-input control; samples are "
            "not simulation-tick locked"
        ),
        "canonical_executable_sha256": EXPECTED_EXE_SHA256,
        "canonical_dat_sha256": EXPECTED_DAT_SHA256,
        "identity": {key: input_report.get(key) for key in identity_keys},
        "input_run": {
            "directory": str(input_dir),
            "report_sha256": input_report_sha,
            "hash_checks_sha256": input_hashes_sha,
            "race_start_gate_log": gate_text,
            "sendinput_helper_log": input_report["controlled_input"].get(
                "sendinput_helper_log"
            ),
            "runner_exit": input_report.get("runner_exit"),
            "runner_result": input_report.get("runner_result"),
        },
        "control_run": {
            "directory": str(control_dir),
            "report_sha256": control_report_sha,
            "hash_checks_sha256": control_hashes_sha,
            "active_race_clock_gate": control_report.get("active_race_clock_gate"),
            "runner_exit": control_report.get("runner_exit"),
            "runner_result": control_report.get("runner_result"),
        },
        "mask_interpretation_boundary": (
            "suppressed_runs_by_mask_overlap is the probe's bitwise flags-and-mask "
            "predicate; it does not prove a particular face was omitted from the screen"
        ),
        "samples": samples,
    }
    output_path = (
        args.output.resolve()
        if args.output
        else input_dir / "same-second-visibility-timeline-comparison.json"
    )
    output_path.write_text(json.dumps(output, indent=2) + "\n", encoding="utf-8")
    print(f"report={output_path}")
    print(f"sha256={sha256(output_path.read_bytes())}")
    for sample in samples:
        print(
            f"second={sample['runner_second']} "
            f"input_runs={sample['input']['total_runs']} "
            f"control_runs={sample['control']['total_runs']} "
            f"input_flags={sample['input']['flag_frequencies']} "
            f"control_flags={sample['control']['flag_frequencies']} "
            f"input_suppressed={sample['input']['suppressed_runs_by_mask_overlap']} "
            f"control_suppressed={sample['control']['suppressed_runs_by_mask_overlap']} "
            f"same_grid={sample['same_live_grid']}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
