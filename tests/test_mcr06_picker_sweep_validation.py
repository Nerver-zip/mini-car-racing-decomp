import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "analysis" / "scripts"))

from score_mcr06_picker_single_fit import (
    EXPECTED_DAT_SHA256,
    EXPECTED_EXE_SHA256,
    validate_sweep,
)


def focused_manifest(center, radius, schema_version=1, offset=0):
    angles = list(range(center - radius, center + radius + 1, 2))
    captures = [
        f"angle-{angle:03d}-step-{step:02d}.png"
        for step, angle in enumerate(angles, start=1)
    ]
    return {
        "schema_version": schema_version,
        "capture_type": "viewer_picker_angle_sweep",
        "model_index": 5,
        "variant_index": 8,
        "dat_resource_id": 352,
        "backface_culling": False,
        "executable_sha256": EXPECTED_EXE_SHA256,
        "dat_sha256": EXPECTED_DAT_SHA256,
        "viewer_mode": "integer_scanline_preview",
        **({"native_picker_angle_offset_degrees": offset} if schema_version == 2 else {}),
        "initial_angle_degrees": 90,
        "capture_scope": "focused_window",
        "focus_center_degrees": center,
        "focus_radius_degrees": radius,
        "angle_step_degrees": 2,
        "angles_degrees": angles,
        "captures": captures,
    }


class PickerSweepValidationTest(unittest.TestCase):
    def validate(self, manifest):
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary)
            (directory / "sweep.json").write_text(
                json.dumps(manifest), encoding="utf-8"
            )
            for name in manifest["captures"]:
                (directory / name).write_bytes(b"synthetic capture marker")
            return validate_sweep(directory, 5, 8)

    def test_accepts_existing_three_frame_focus(self):
        manifest = focused_manifest(256, 2)
        self.assertEqual(len(self.validate(manifest)["captures"]), 3)

    def test_accepts_contiguous_eleven_frame_focus(self):
        manifest = focused_manifest(230, 10)
        self.assertEqual(len(self.validate(manifest)["captures"]), 11)

    def test_accepts_empirically_calibrated_schema_two_sweep(self):
        manifest = focused_manifest(340, 2, schema_version=2, offset=-16)
        self.assertEqual(self.validate(manifest)["native_picker_angle_offset_degrees"], -16)

    def test_rejects_out_of_range_calibration_offset(self):
        manifest = focused_manifest(340, 2, schema_version=2, offset=-181)
        with self.assertRaisesRegex(ValueError, "pinned unculled"):
            self.validate(manifest)

    def test_rejects_non_integer_calibration_offset(self):
        manifest = focused_manifest(340, 2, schema_version=2, offset=True)
        with self.assertRaisesRegex(ValueError, "pinned unculled"):
            self.validate(manifest)

    def test_rejects_a_focused_window_with_a_missing_angle(self):
        manifest = focused_manifest(230, 10)
        manifest["captures"].pop(5)
        with self.assertRaisesRegex(ValueError, "pinned unculled"):
            self.validate(manifest)

    def test_rejects_manifest_angles_that_do_not_match_the_capture_names(self):
        manifest = focused_manifest(230, 10)
        manifest["angles_degrees"][5] = 232
        with self.assertRaisesRegex(ValueError, "pinned unculled"):
            self.validate(manifest)


if __name__ == "__main__":
    unittest.main()
