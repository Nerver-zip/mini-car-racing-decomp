"""Asset-free checks for the garage animation counter fit."""

import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "analysis/scripts"))
try:
    import numpy as np
    import mcr_garage_frames as garage
except ImportError:
    np = garage = None


@unittest.skipIf(garage is None, "numpy or Pillow is not installed")
class FitTest(unittest.TestCase):
    def setUp(self):
        self.states = np.zeros((3, 48, 64, 3), int)
        self.states[1, :, :32] = 10
        self.states[2, :, :32] = 11  # one level from frame 1
        self.banks = {158: self.states}
        self.mask = np.ones((48, 64), bool)

    def test_prefers_the_exact_frame_among_near_ones(self):
        fit = garage.fit_control(self.states[2], self.states[0], self.banks, self.mask)
        self.assertEqual(fit, (158, 2, 0, 0, 0))

    def test_reports_hidden_differences_and_ignores_other_controls(self):
        self.mask[:, :32] = False
        fit = garage.fit_control(self.states[1], self.states[0], self.banks, self.mask)
        self.assertEqual(fit[4], 2)
        self.assertIsNone(garage.fit_control(
            self.states[1], self.states[0] + 5, self.banks, self.mask))

    def test_pointer_mask_covers_only_the_sprite(self):
        shape = np.zeros((32, 32), bool)
        shape[0, 0] = shape[5, 3] = True
        mask = garage.pointer_mask(12, (22, 378), shape)
        self.assertEqual(int((~mask).sum()), 2)
        self.assertFalse(mask[5, 3])

    def test_step_field_is_set_and_removed(self):
        text = json.dumps({"steps": [{"capture": "a"}]}, indent=2) + "\n"
        changed = garage.set_step_field(text, "a", "6:3")
        self.assertEqual(json.loads(changed)["steps"][0]["garage_frames"], "6:3")
        self.assertEqual(garage.set_step_field(changed, "a", ""), text)

    def test_tracked_step_fields_are_well_formed(self):
        for path in (ROOT / "analysis/qa_harness/scenarios").glob("frontend-*.json"):
            for step in json.loads(path.read_text())["steps"]:
                for pair in filter(None, step.get("garage_frames", "").split(",")):
                    control, counter = map(int, pair.split(":"))
                    self.assertTrue(0 <= control < len(garage.CONTROLS), path.name)
                    self.assertGreaterEqual(counter, 0, path.name)


if __name__ == "__main__":
    unittest.main()
