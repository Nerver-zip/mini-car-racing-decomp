"""Frontend transition coverage checks; needs no game data or built dumper."""

import copy
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "analysis/scripts"))
import mcr_frontend_transition_coverage as coverage  # noqa: E402


class FrontendTransitionCoverageTest(unittest.TestCase):
    def setUp(self):
        self.dump = json.loads((ROOT / coverage.EDGES).read_text(encoding="utf-8"))
        self.curated = json.loads((ROOT / coverage.CURATED).read_text(encoding="utf-8"))

    def test_curated_citations_and_edges_are_valid(self):
        self.assertEqual(coverage.validate(self.curated, self.dump, ROOT), [])

    def test_committed_summary_is_current(self):
        self.assertEqual((ROOT / coverage.OUTPUT).read_text(encoding="utf-8"),
                         coverage.render(self.curated, self.dump))

    def test_committed_edges_keep_the_generated_layout(self):
        self.assertEqual((ROOT / coverage.EDGES).read_text(encoding="utf-8"),
                         coverage.serialise(self.dump))

    def test_committed_edges_cover_the_current_scenarios(self):
        lines = coverage.scenario_input(ROOT).splitlines()
        names = [line.split("\t")[1] for line in lines if line.startswith("scenario\t")]
        self.assertEqual(names, [s["name"] for s in self.dump["scenarios"]])
        for scenario in self.dump["scenarios"]:
            path = ROOT / coverage.SCENARIOS / f"{scenario['name']}.json"
            steps = json.loads(path.read_text(encoding="utf-8"))["steps"]
            self.assertEqual(scenario["steps"], len(steps), scenario["name"])

    def test_unlisted_edges_default_to_unobserved(self):
        curated = {**self.curated, "rules": []}
        rows = coverage.statuses(curated, self.dump)
        self.assertEqual(coverage.count(rows)["unobserved"], len(self.dump["edges"]))

    def test_totals_partition_the_denominator(self):
        result = coverage.count(coverage.statuses(self.curated, self.dump))
        for values in (coverage.ORIGINAL, coverage.VERIFY):
            self.assertEqual(sum(result[v] for v in values), result["total"])

    def test_unsupported_citations_are_rejected(self):
        curated = copy.deepcopy(self.curated)
        curated["rules"][0]["quote"] = "a sentence that no note contains"
        curated["rules"][1]["edges"].append("main_menu nothing -> main_menu:ignored")
        curated["rules"][2]["edges"].append(curated["rules"][3]["edges"][0])
        errors = "\n".join(coverage.validate(curated, self.dump, ROOT))
        self.assertIn("quote not found", errors)
        self.assertIn("no such native edge", errors)
        self.assertIn("edge already in rule", errors)


if __name__ == "__main__":
    unittest.main()
