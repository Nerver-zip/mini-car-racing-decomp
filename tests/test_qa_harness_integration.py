"""Local integration tests for the differential QA harness (MCR-10 & MCR-09 viewers)."""

from __future__ import annotations

import os
import pathlib
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from analysis.qa_harness.comparator import compare_runs
from analysis.qa_harness.native_adapter import (
    probe_native_capabilities,
    run_native_replay,
)
from analysis.qa_harness.scenario import Scenario, KeySpan, scenario_to_mcrtrace, scenario_to_original_replay
from analysis.qa_harness.telemetry import (
    classify_original_run,
    filter_sim_records,
    load_telemetry_bin,
    names_to_mask,
    telemetry_to_original_replay,
)

DAT_PATH = ROOT / "extracted" / "asphalt-duell" / "datfile.dat"
CACHED_GREEN_DIR = pathlib.Path(
    os.environ.get(
        "MCR_QA_CACHED_GREEN_DIR",
        str(ROOT / "analysis" / "raw" / "qa-harness" / "cached-green-left-turn" / "original"),
    )
)
CACHED_FALSE_START_DIR = ROOT / "analysis" / "raw" / "qa-harness" / "verify-left-turn" / "original"


def _find_mcr10_viewer() -> pathlib.Path | None:
    candidates = []
    if env_v := os.environ.get("MCR_QA_MCR10_VIEWER"):
        candidates.append(pathlib.Path(env_v))
    candidates.extend([
        ROOT / "build" / "dev" / "mcr_race_viewer",
        ROOT / "analysis" / "raw" / "qa-harness" / "mcr10-build" / "mcr_race_viewer",
    ])
    for cand in candidates:
        if cand.is_file():
            caps = probe_native_capabilities(cand)
            if caps.supports_original_drive_replay:
                return cand
    return None


def _find_mcr09_capable_viewer() -> pathlib.Path | None:
    for cand in (
        ROOT / "build" / "dev" / "mcr_race_viewer",
        ROOT / "analysis" / "raw" / "qa-harness" / "mcr10-build" / "mcr_race_viewer",
    ):
        if cand.is_file():
            caps = probe_native_capabilities(cand)
            if caps.supports_drive_replay or caps.supports_legacy_drive_replay:
                return cand
    return None


MCR10_VIEWER = _find_mcr10_viewer()
MCR09_VIEWER = _find_mcr09_capable_viewer()
CACHED_GREEN_BIN = CACHED_GREEN_DIR / "qa-io" / "telemetry.bin"
CACHED_FALSE_START_BIN = CACHED_FALSE_START_DIR / "qa-io" / "telemetry.bin"


class QaHarnessIntegrationTest(unittest.TestCase):
    @unittest.skipUnless(
        DAT_PATH.is_file() and MCR10_VIEWER is not None,
        "requires local datfile.dat and an MCR-10 capable mcr_race_viewer",
    )
    def test_mcr10_viewer_accepts_generated_original_replays_across_contexts(self):
        assert MCR10_VIEWER is not None
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = pathlib.Path(tmp)
            for course, model, variant in ((0, 2, 8), (0, 0, 0), (11, 7, 12)):
                sc = Scenario(
                    name=f"smoke_c{course}_m{model}_v{variant}",
                    description="Short multi-context MCR-10 replay smoke",
                    max_sim_ticks=15,
                    spans=(
                        KeySpan(0, 6, names_to_mask("up")),
                        KeySpan(6, 15, names_to_mask("up,left")),
                    ),
                    course=course,
                    model=model,
                    variant=variant,
                )
                trace_path = tmp_path / f"c{course}_m{model}_v{variant}.mcrtrace"
                trace_path.write_text(
                    scenario_to_original_replay(sc, dat_source=DAT_PATH),
                    encoding="utf-8",
                )
                out_dir = tmp_path / f"run_c{course}_m{model}_v{variant}"
                res = run_native_replay(
                    trace_path,
                    out_dir,
                    course=course,
                    model=model,
                    variant=variant,
                    capture_ticks=[1, 15],
                    viewer_path=MCR10_VIEWER,
                    dat_path=DAT_PATH,
                    backend="original",
                )
                self.assertEqual(res.mode, "original-drive-replay")
                self.assertEqual(res.schema, "original_vehicle_state")
                self.assertEqual([r.tick for r in res.records], list(range(1, 16)))
                # Left steer at tick 6..14 must be negative (-1.0) in OriginalVehicleState CSV.
                self.assertEqual(res.records[10].input_steering, -1.0)
                self.assertEqual(res.records[10].input_throttle, 1.0)
                self.assertIn(1, res.captures)
                self.assertIn(15, res.captures)

    @unittest.skipUnless(
        DAT_PATH.is_file() and MCR10_VIEWER is not None and CACHED_GREEN_BIN.is_file(),
        "requires local datfile.dat, MCR-10 viewer, and cached green-light Original run",
    )
    def test_mcr10_viewer_cached_green_left_turn_full_comparison(self):
        assert MCR10_VIEWER is not None
        all_recs = load_telemetry_bin(CACHED_GREEN_BIN)
        sim_recs = filter_sim_records(all_recs)
        status = classify_original_run(all_recs)
        self.assertEqual(status["outcome"], "valid_drive")
        self.assertFalse(status["false_start_detected"])
        self.assertEqual(len(sim_recs), 360)
        self.assertEqual(status["green_light_sim_ticks"], 360)
        self.assertGreater(status["max_speed"], 1.8)

        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = pathlib.Path(tmp)
            trace_path = tmp_path / "left_turn_original.mcrtrace"
            trace_path.write_text(
                telemetry_to_original_replay(
                    sim_recs, dat_source=DAT_PATH, course=0, model=2, variant=8
                ),
                encoding="utf-8",
            )
            orig_frames = CACHED_GREEN_DIR / "qa-io" / "frames"
            cap_ticks = [1, 120, 181, 241, 360] if orig_frames.is_dir() else []
            nat = run_native_replay(
                trace_path,
                tmp_path / "native",
                course=0,
                model=2,
                variant=8,
                capture_ticks=cap_ticks,
                viewer_path=MCR10_VIEWER,
                dat_path=DAT_PATH,
                backend="original",
            )
            self.assertEqual(nat.mode, "original-drive-replay")
            self.assertEqual(nat.schema, "original_vehicle_state")
            self.assertEqual(len(nat.records), 360)

            report = compare_runs(
                sim_recs,
                nat.records,
                orig_frames_dir=orig_frames if orig_frames.is_dir() else None,
                native_frames_dir=tmp_path / "native" / "frames",
                out_dir=tmp_path / "cmp",
                native_mode=nat.mode,
                native_schema=nat.schema,
                expected_ticks=360,
                all_original_records=all_recs,
            )
            self.assertEqual(report["aligned_ticks"], 360)
            self.assertEqual(report["original_run_status"]["outcome"], "valid_drive")
            # Tick 0 spawn parity (< 0.01 planar & yaw) against MCR-10 start state.
            tick0 = report["sampled_ticks"][0]
            self.assertLess(abs(tick0["orig_pos"][0] - tick0["native_pos"][0]), 0.01)
            self.assertLess(abs(tick0["orig_pos"][1] - tick0["native_pos"][1]), 0.02)
            # Steering sign preserved (-1.0 for left) & both turn CCW (yaw increases) leftwards.
            self.assertEqual(nat.records[150].input_steering, -1.0)
            self.assertGreater(sim_recs[239].yaw, sim_recs[119].yaw)
            self.assertGreater(nat.records[239].heading_radians, nat.records[119].heading_radians)
            if orig_frames.is_dir():
                self.assertEqual(len(report["image_comparisons"]), 5)
                for im in report["image_comparisons"]:
                    p = pathlib.Path(im["triptych_png"])
                    self.assertTrue(p.read_bytes().startswith(b"\x89PNG\r\n\x1a\n"))

    @unittest.skipUnless(
        DAT_PATH.is_file() and (MCR10_VIEWER or MCR09_VIEWER) and CACHED_FALSE_START_BIN.is_file(),
        "requires local datfile.dat, viewer, and cached pre-green false-start run",
    )
    def test_false_start_distinction_rejects_default_and_allows_explicit(self):
        viewer = MCR10_VIEWER or MCR09_VIEWER
        assert viewer is not None
        all_recs = load_telemetry_bin(CACHED_FALSE_START_BIN)
        sim_recs = filter_sim_records(all_recs)
        status = classify_original_run(all_recs)
        self.assertEqual(status["outcome"], "false_start")
        self.assertTrue(status["false_start_detected"])

        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = pathlib.Path(tmp)
            trace_path = tmp_path / "fs.mcrtrace"
            if viewer == MCR10_VIEWER:
                trace_path.write_text(
                    telemetry_to_original_replay(
                        sim_recs, dat_source=DAT_PATH, course=0, model=2, variant=8
                    ),
                    encoding="utf-8",
                )
            else:
                from analysis.qa_harness.telemetry import telemetry_to_mcrtrace
                trace_path.write_text(telemetry_to_mcrtrace(sim_recs), encoding="utf-8")
            nat = run_native_replay(
                trace_path,
                tmp_path / "native",
                course=0,
                model=2,
                variant=8,
                viewer_path=viewer,
                dat_path=DAT_PATH,
            )
            with self.assertRaises(ValueError):
                compare_runs(
                    sim_recs,
                    nat.records,
                    out_dir=tmp_path / "cmp_reject",
                    native_mode=nat.mode,
                    native_schema=nat.schema,
                    expected_ticks=len(sim_recs),
                    all_original_records=all_recs,
                    allow_false_start=False,
                )
            report = compare_runs(
                sim_recs,
                nat.records,
                out_dir=tmp_path / "cmp_allow",
                native_mode=nat.mode,
                native_schema=nat.schema,
                expected_ticks=len(sim_recs),
                all_original_records=all_recs,
                allow_false_start=True,
            )
            self.assertEqual(report["original_run_status"]["outcome"], "false_start")

    @unittest.skipUnless(
        DAT_PATH.is_file() and MCR09_VIEWER is not None,
        "requires local datfile.dat and an MCR-09 / legacy-capable mcr_race_viewer",
    )
    def test_mcr09_backward_compatibility(self):
        assert MCR09_VIEWER is not None
        sc = Scenario(
            name="mcr09_compat",
            description="20-tick MCR-09 compatibility check",
            max_sim_ticks=20,
            spans=(KeySpan(0, 20, names_to_mask("up,left")),),
        )
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = pathlib.Path(tmp)
            trace_path = tmp_path / "v2.mcrtrace"
            trace_path.write_text(scenario_to_mcrtrace(sc), encoding="utf-8")
            res = run_native_replay(
                trace_path,
                tmp_path / "native",
                course=0,
                model=2,
                variant=8,
                viewer_path=MCR09_VIEWER,
                dat_path=DAT_PATH,
                backend="mcr09",
            )
            self.assertIn(res.mode, ("mcr09-drive-replay", "mcr10-legacy-drive-replay"))
            self.assertEqual(res.schema, "mcr09_vehicle_state")
            self.assertEqual(len(res.records), 20)


if __name__ == "__main__":
    if "--ctest-skip-77" in sys.argv:
        sys.argv.remove("--ctest-skip-77")
        if not (DAT_PATH.is_file() and (MCR10_VIEWER is not None or MCR09_VIEWER is not None)):
            print("SKIP: local datfile.dat and mcr_race_viewer not available")
            raise SystemExit(77)
    unittest.main()
