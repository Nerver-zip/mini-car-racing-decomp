"""Verify successful-run markers cannot bless incomplete captures."""

import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "analysis/scripts"))
from frontend_run_integrity import record_success  # noqa: E402
from mcr_frontend_parity import find_native  # noqa: E402


class RunIntegrityTest(unittest.TestCase):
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
