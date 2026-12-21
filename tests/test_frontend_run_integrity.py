"""Verify successful-run markers cannot bless incomplete captures."""

import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "analysis/scripts"))
sys.path.insert(0, str(ROOT))
from analysis.qa_harness.classic_regression import compare, digest  # noqa: E402
from analysis.qa_harness.gamepad_driver import Sample, pad_samples  # noqa: E402
from frontend_run_integrity import record_success, record_versus_seed  # noqa: E402
from mcr_frontend_parity import find_native  # noqa: E402


class RunIntegrityTest(unittest.TestCase):
    def test_different_pickup_seeds_are_different_comparison_inputs(self):
        with tempfile.TemporaryDirectory() as temp:
            def capture(label, env):
                run = Path(temp) / label
                run.mkdir()
                scenario = {"name": "versus", "steps": [{"expect": "exit"}]}
                record_versus_seed(scenario, env)
                (run / "metadata.json").write_text(json.dumps({
                    "scenario": scenario, "native_executable_sha256": label}))
                (run / "states.txt").write_text("course_selector\n")
                (run / "sounds.txt").write_text("")
                record_success(run, scenario)
                return run

            seed = {"MCR_QA_VERSUS_SEED": "10000"}
            before = capture("release", seed)
            same = capture("classic", {**seed, "DISPLAY": ":7"})
            self.assertEqual(compare(before, same)["mismatches"], {})
            for run in (capture("clock", {}), capture("different", {"MCR_QA_VERSUS_SEED": "0"})):
                with self.assertRaisesRegex(ValueError, "different scenarios"):
                    compare(before, run)

    def test_gamepad_samples_wait_for_the_complete_row(self):
        log = ("race_box_open\n"
               "pad_sample 480 0 3 -1 1 1 0.125 60\r\n"
               "pad_sample 480 1 -1 0 0 0 0 60\n"
               "pad_sample 486 0 3 0.61 0.71 0 0.25 5")
        self.assertEqual(list(pad_samples(log)), [
            Sample(480, 0, 3, -1, 1, 1, 0.125, 60),
            Sample(480, 1, -1, 0, 0, 0, 0, 60)])
        self.assertEqual(list(pad_samples(log + "9\n"))[-1],
                         Sample(486, 0, 3, 0.61, 0.71, 0, 0.25, 59))
        with self.assertRaises(ValueError):
            list(pad_samples("pad_sample 486 0 3\n"))

    def test_idle_controller_requires_explicit_fixture_and_separate_profile(self):
        with tempfile.TemporaryDirectory() as temp:
            before, after = (Path(temp) / name for name in ("classic", "enhanced"))
            fixture = Path(temp) / "virtual-gamepad.so"
            fixture.write_bytes(b"controller fixture")
            scenario = {"name": "idle", "steps": [{"expect": "exit"}], "profile": "save.ini"}
            for run in (before, after):
                run.mkdir()
                metadata = {"scenario": scenario, "native_executable_sha256": run.name}
                if run == after:
                    metadata["enhanced_idle_gamepad_sha256"] = digest(fixture)
                (run / "metadata.json").write_text(json.dumps(metadata))
                (run / "states.txt").write_text("menu\n")
                (run / "sounds.txt").write_text("")
                record_success(run, scenario)
            (before / "save.ini").write_bytes(b"driver")
            enhanced = after / "user/mini-car-racing/enhanced/AsphaltDuell.ini"
            enhanced.parent.mkdir(parents=True)
            enhanced.write_bytes(b"driver")
            with self.assertRaisesRegex(ValueError, "unexpected experience"):
                compare(before, after)
            self.assertEqual(compare(before, after, idle_gamepad=fixture)["mismatches"], {})
            enhanced.write_bytes(b"other")
            self.assertIn("profile", compare(before, after, idle_gamepad=fixture)["mismatches"])
            fixture.write_bytes(b"another fixture")
            with self.assertRaisesRegex(ValueError, "idle controller"):
                compare(before, after, idle_gamepad=fixture)

    def test_classic_checks_progress_inputs_and_fixed_ticks(self):
        with tempfile.TemporaryDirectory() as temp:
            before, after = (Path(temp) / name for name in ("old", "new"))
            scenario = {"name": "case", "steps": [{"capture": "entry"},
                                                   {"capture": "live", "screen_capture": True}],
                        "profile": "driver.ini", "env": {"MCR_QA_RACE_CAPTURE_TICKS": "1:30"}}
            frame = b"P6\n640 480\n255\n" + bytes(640 * 480 * 3)
            for run in (before, after):
                run.mkdir()
                (run / "metadata.json").write_text(json.dumps({
                    "scenario": scenario, "native_executable_sha256": run.name}))
                (run / "entry.bmp").write_bytes(run.name.encode())
                (run / "live.bmp").write_bytes(run.name.encode())
                (run / "driver.ini").write_bytes(b"saved")
                (run / "input-script.txt").write_text("1 10 1\n")
                (run / "states.txt").write_text("menu\nrace\n")
                (run / "sounds.txt").write_text("1\n")
                (run / "race1_30.ppm").write_bytes(frame)
                record_success(run, scenario)
            (after / "states.txt").write_text("menu\nmenu\nrace\n")
            row = compare(before, after)
            self.assertEqual(row["different_frames"], ["entry.bmp", "live.bmp"])
            self.assertEqual(row["mismatches"], {})
            self.assertEqual(compare(before, after, strict_menus=True)["mismatches"],
                             {"menus": ["entry.bmp"]})
            (after / "race1_30.ppm").write_bytes(frame[:-1] + b"x")
            (after / "driver.ini").write_bytes(b"other")
            (after / "states.txt").write_text("menu\n")
            (after / "sounds.txt").write_text("1\n1\n")
            self.assertEqual(set(compare(before, after)["mismatches"]),
                             {"profile", "race", "states", "sounds"})
            (after / "input-script.txt").write_text("1 9 1\n")
            with self.assertRaisesRegex(ValueError, "different scenarios"):
                compare(before, after)
            (after / "entry.bmp").write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "changed capture"):
                compare(before, after)

    def test_mismatched_metadata_does_not_authorize_captures(self):
        with tempfile.TemporaryDirectory() as temp:
            directory = Path(temp)
            scenario = {"name": "case", "steps": [{"capture": "first"}]}
            (directory / "metadata.json").write_text(
                json.dumps({"scenario": {"name": "different", "steps": []}}))
            (directory / "first.bmp").write_bytes(b"frame")
            with self.assertRaisesRegex(RuntimeError, "metadata does not match"):
                record_success(directory, scenario)
            self.assertFalse((directory / "success.json").exists())

    def test_marker_requires_all_captures_and_records_hashes(self):
        with tempfile.TemporaryDirectory() as temp:
            runs = Path(temp)
            directory = runs / "case" / "run"
            directory.mkdir(parents=True)
            scenario = {"name": "case", "steps": [
                {"capture": "first"}, {"capture": "second"}]}
            (directory / "metadata.json").write_text(json.dumps({"scenario": scenario}))
            (directory / "first.bmp").write_bytes(b"first")
            with self.assertRaisesRegex(RuntimeError, "missing capture"):
                record_success(directory, scenario)
            self.assertFalse((directory / "success.json").exists())
            (directory / "second.bmp").write_bytes(b"second")
            record_success(directory, scenario)
            marker = json.loads((directory / "success.json").read_text())
            self.assertEqual(marker["status"], "passed")
            self.assertEqual(find_native(runs, "case", "second", scenario),
                             directory / "second.bmp")
            (directory / "metadata.json").write_text("{}")
            self.assertIsNone(find_native(runs, "case", "second", scenario))
            (directory / "metadata.json").write_text(json.dumps({"scenario": scenario}))
            (directory / "second.bmp").write_bytes(b"changed")
            self.assertIsNone(find_native(runs, "case", "second", scenario))

    def test_quit_step_needs_no_capture(self):
        # A session that quits through the menu leaves no frame for that step.
        with tempfile.TemporaryDirectory() as temp:
            directory = Path(temp)
            scenario = {"name": "case", "steps": [
                {"capture": "first", "expect": "main_menu"}, {"expect": "exit"}]}
            (directory / "metadata.json").write_text(json.dumps({"scenario": scenario}))
            (directory / "first.bmp").write_bytes(b"first")
            record_success(directory, scenario)
            marker = json.loads((directory / "success.json").read_text())
            self.assertEqual(list(marker["captures"]), ["first.bmp"])


if __name__ == "__main__":
    unittest.main()
