import hashlib
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "analysis" / "scripts"))

from analysis.scripts.probe_mcr06_race_visibility import (
    candidate_texture_count,
    first_variant_resource_id,
    race_command,
    selected_vehicle_metadata,
)


class RaceVisibilityProbeTest(unittest.TestCase):
    def test_variant_metadata_supports_different_model_texture_counts(self):
        for first_id, texture_count in ((266, 8), (279, 8), (253, 7)):
            with self.subTest(first_id=first_id, texture_count=texture_count):
                variants = {
                    resource_id: [
                        bytes([texture_index]) for texture_index in range(texture_count)
                    ]
                    for resource_id in range(first_id, first_id + 13)
                }
                self.assertEqual(first_variant_resource_id(variants), first_id)
                self.assertEqual(candidate_texture_count(variants), texture_count)

    def test_variant_metadata_rejects_gaps_and_mixed_texture_counts(self):
        with self.assertRaisesRegex(ValueError, "not contiguous"):
            first_variant_resource_id({266: [b"x"], 268: [b"x"]})
        with self.assertRaisesRegex(ValueError, "one texture count"):
            candidate_texture_count({266: [b"x"], 267: [b"x", b"y"]})

    def test_micro_race_command_captures_selection_and_controlled_frames(self):
        command, environment, capture_second = race_command(
            Path("/read-only/reference.iso"),
            "second-next",
            advance_race_start=True,
            drive_forward=True,
            select_micro=True,
        )
        windows = [command[index:index + 4] for index in range(len(command) - 3)]
        self.assertIn(["--click-after", "85", "466", "373"], windows)
        self.assertIn(["--click-after", "88", "466", "373"], windows)
        self.assertIn(["--key-hold-after", "114", "Up", "3000"], windows)
        pairs = [command[index:index + 2] for index in range(len(command) - 1)]
        self.assertIn(["--capture-at", "90"], pairs)
        self.assertEqual(capture_second, 118)
        self.assertEqual(environment["MCR03_TIMEOUT_SECONDS"], "120")

    def test_selected_vehicle_metadata_records_the_picker_capture_hash(self):
        self.assertIsNone(selected_vehicle_metadata(False, Path("/not-used")))
        with tempfile.TemporaryDirectory() as temp_dir:
            run_dir = Path(temp_dir)
            screenshot = run_dir / "picker-90s.png"
            screenshot.write_bytes(b"isolated picker screenshot")
            metadata = selected_vehicle_metadata(True, run_dir)
            self.assertIsNotNone(metadata)
            self.assertEqual(metadata["label"], "Micro")
            self.assertEqual(metadata["model_row"], 0)
            self.assertEqual(
                metadata["picker_screenshot_sha256"],
                hashlib.sha256(screenshot.read_bytes()).hexdigest(),
            )


if __name__ == "__main__":
    unittest.main()
