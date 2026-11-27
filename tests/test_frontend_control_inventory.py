"""Frontend control inventory checks; needs no game data."""

import copy
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "analysis/scripts"))
import mcr_frontend_control_inventory as inventory  # noqa: E402


class FrontendControlInventoryTest(unittest.TestCase):
    def setUp(self):
        self.data = json.loads((ROOT / inventory.INPUT).read_text(encoding="utf-8"))

    def test_curated_input_is_valid(self):
        self.assertEqual(inventory.validate(self.data, ROOT), [])

    def test_committed_summary_is_current(self):
        self.assertEqual((ROOT / inventory.OUTPUT).read_text(encoding="utf-8"),
                         inventory.render(self.data))

    def test_bad_status_and_duplicate_are_rejected(self):
        data = copy.deepcopy(self.data)
        controls = data["templates"][0]["controls"]
        controls[0]["original"]["status"] = "probably"
        controls.append(copy.deepcopy(controls[1]))
        errors = "\n".join(inventory.validate(data, ROOT))
        self.assertIn("bad original status", errors)
        self.assertIn("duplicate control", errors)

    def test_totals_partition_the_denominator(self):
        controls = [c for t in self.data["templates"] for c in t["controls"]]
        result = inventory.totals(controls)
        for statuses in (inventory.ORIGINAL, inventory.NATIVE):
            self.assertEqual(sum(result[s] for s in statuses), result["total"])

    def test_actionable_excludes_static_and_group_boxes(self):
        def control(identifier, window_class, style=0):
            return {"id": identifier, "class": window_class, "style": style}
        templates = {1: {"controls": [
            control(10, 0x82, 0x100), control(11, 0x80, 7), control(12, 0x80, 3),
            control(13, 0x80), control(14, 0x84)]}}
        self.assertEqual(inventory.actionable(templates),
                         {(1, 12): ("check",), (1, 13): ("button",), (1, 14): ("slider",)})

    def test_template_comparison_reports_both_directions(self):
        data = {"templates": [{"id": "0x01", "controls": [
            {"id": "0x2", "kind": "button"}]}]}
        templates = {1: {"controls": [{"id": 3, "class": 0x80, "style": 0}]}}
        errors = "\n".join(inventory.compare_templates(data, templates))
        self.assertIn("0x01/0x3: actionable control not curated", errors)
        self.assertIn("0x01/0x2: curated control not in the template", errors)


if __name__ == "__main__":
    unittest.main()
