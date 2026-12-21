"""The optional comparison inventory must never admit an invalid capture."""
from __future__ import annotations

import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from analysis.qa_harness import fun_capture, oracle_evidence as evidence


class EvidenceTests(unittest.TestCase):
    def setUp(self):
        root = tempfile.TemporaryDirectory()
        self.addCleanup(root.cleanup)
        self.repo = Path(root.name).resolve()

    def capture(self, name, clicks=0):
        path = self.repo / evidence.READINESS / name
        runner = self.repo / evidence.FOLLOWUP / ("run-" + name)
        (path / "qa-io").mkdir(parents=True)
        runner.mkdir(parents=True)
        (path / "manifest.json").write_text(json.dumps({"evidence_dir": str(runner)}))
        (path / "plan.json").write_text(json.dumps({"qa_clicks": [[]] * clicks}))
        # These empty placeholders are deliberately invalid. Discovery tests
        # presence and must leave the real readers responsible for validation.
        for log in ("runner_stdout.log", "qa-io/shim.log"):
            (path / log).touch()
        for log in ("smoke.log", "game-display-check.log", "result.txt"):
            (runner / log).touch()
        return path, runner

    def test_only_omit_consumers_and_restore_after_recovery(self):
        _, first = self.capture("a")
        _, second = self.capture("b")
        index = "single\ta\nrepeat\ta\tb\nother\tb\n"
        for root, expected in ((first, ["single", "repeat"]), (second, ["repeat", "other"])):
            smoke = root / "smoke.log"
            smoke.unlink()
            report = evidence.inventory(self.repo, index)
            self.assertEqual(report["unavailable"], expected)
            self.assertEqual(report["tests"]["repeat"], ["a", "b"])
            smoke.touch()
            self.assertEqual(evidence.inventory(self.repo, index)["unavailable"], [])

    def test_all_required_logs_and_ordered_click_frames_are_indexed(self):
        path, runner = self.capture("menu", clicks=2)
        files = [path / "runner_stdout.log", path / "qa-io/shim.log",
                 runner / "smoke.log", runner / "game-display-check.log", runner / "result.txt",
                 runner / "qa-clicks.txt", runner / "picker-qa-1.ppm", runner / "picker-qa-2.ppm"]
        for file in files:
            file.touch()
        for file in files:
            with self.subTest(file=file):
                file.unlink()
                report = evidence.inventory(self.repo, "case\tmenu")
                self.assertEqual(report["unavailable"], ["case"])
                self.assertEqual(report["captures"]["menu"]["missing"], [str(file.relative_to(self.repo))])
                file.touch()

    def test_present_broken_records_still_reach_strict_reader(self):
        _, runner = self.capture("broken")
        self.assertEqual(evidence.inventory(self.repo, "case\tbroken")["unavailable"], [])
        with patch.object(fun_capture, "REPO_ROOT", self.repo):
            with self.assertRaisesRegex(ValueError, "unverified display isolation"):
                fun_capture.check_isolation(runner)

    def test_certification_retention_does_not_change_ctest_selection(self):
        from analysis.qa_harness import oracle_suite as suite

        index = "local\tn1a\n"
        self.capture("n1a")
        self.assertEqual(evidence.inventory(self.repo, index)["unavailable"], [])
        report = evidence.inventory(self.repo, index, certification=True)
        cases = {key.removeprefix("oracle-suite/") for key in report["tests"] if key != "local"}
        self.assertTrue(cases <= set(suite.PROFILES["certification"]))
        self.assertEqual(len(cases), 96)
        self.assertEqual(report["tests"]["oracle-suite/repeat-n1"], ["n1a", "n1b"])
        self.assertNotIn("oracle-suite/n1", report["unavailable"])
        self.assertIn("oracle-suite/repeat-n1", report["unavailable"])
        for case in (*suite.LUNAR, *suite.CHAMPIONSHIP_LOCAL, *suite.CHAMPIONSHIP_LEAGUE):
            self.assertEqual(report["tests"]["oracle-suite/" + case], [case, case + "-repeat"])

    def test_absence_is_distinct_from_malformed_or_foreign_metadata(self):
        self.assertEqual(evidence.inventory(self.repo, "case\tmissing")["unavailable"], ["case"])
        path, runner = self.capture("bad")
        (path / "plan.json").unlink()
        report = evidence.inventory(self.repo, "case\tbad")
        self.assertEqual(report["unavailable"], ["case"])
        self.assertEqual(report["captures"]["bad"]["runner"], str(runner.relative_to(self.repo)))
        manifest = path / "manifest.json"
        manifest.unlink()
        self.assertEqual(evidence.inventory(self.repo, "case\tbad")["unavailable"], ["case"])
        manifest.write_text("invalid")
        report = evidence.inventory(self.repo, "case\tbad")
        self.assertEqual(report["unavailable"], [])
        self.assertIn("error", report["captures"]["bad"])
        manifest.write_text(json.dumps({"evidence_dir": str(self.repo / "outside")}))
        report = evidence.inventory(self.repo, "case\tbad")
        self.assertEqual(report["unavailable"], [])
        self.assertIn("unexpected runner location", report["captures"]["bad"]["error"])
        with self.assertRaisesRegex(ValueError, "capture directory name"):
            evidence.inventory(self.repo, "case\t../outside")


if __name__ == "__main__":
    unittest.main()
