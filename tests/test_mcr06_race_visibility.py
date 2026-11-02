import hashlib
import importlib.util
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "analysis" / "scripts"))

from analysis.scripts.probe_mcr06_race_visibility import (
    DRIVE_TIMELINE_CAPTURE_SECONDS,
    DRIVE_FORWARD_GATE_AFTER_SECOND,
    DRIVE_FORWARD_GATE_TIMEOUT_SECONDS,
    DRIVE_FORWARD_HOLD_MS,
    candidate_texture_count,
    first_variant_resource_id,
    race_command,
    selection_attempt_metadata,
)

key_helper_spec = importlib.util.spec_from_file_location(
    "mcr03_x11_key", ROOT / "analysis" / "scripts" / "mcr03-x11-key.py"
)
key_helper = importlib.util.module_from_spec(key_helper_spec)
key_helper_spec.loader.exec_module(key_helper)
race_start_lamp_pixel_counts = key_helper.race_start_lamp_pixel_counts
race_start_signal_phase = key_helper.race_start_signal_phase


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
        click_windows = [command[index:index + 4] for index in range(len(command) - 3)]
        gate_windows = [command[index:index + 5] for index in range(len(command) - 4)]
        self.assertIn(["--click-after", "85", "466", "373"], click_windows)
        self.assertIn(["--click-after", "88", "466", "373"], click_windows)
        self.assertIn(
            [
                "--key-hold-after-race-start",
                str(DRIVE_FORWARD_GATE_AFTER_SECOND),
                str(DRIVE_FORWARD_GATE_TIMEOUT_SECONDS),
                "Up",
                str(DRIVE_FORWARD_HOLD_MS),
            ],
            gate_windows,
        )
        pairs = [command[index:index + 2] for index in range(len(command) - 1)]
        self.assertIn(["--capture-at", "90"], pairs)
        self.assertEqual(capture_second, DRIVE_TIMELINE_CAPTURE_SECONDS[-1])
        self.assertEqual(environment["MCR03_TIMEOUT_SECONDS"], "136")
        self.assertEqual(environment["MCR03_CAPTURE_DELAY_SECONDS"], "130")
        captures = [
            command[index + 1]
            for index, argument in enumerate(command[:-1])
            if argument == "--capture-at"
        ]
        self.assertEqual(captures[-len(DRIVE_TIMELINE_CAPTURE_SECONDS):], [
            str(second) for second in DRIVE_TIMELINE_CAPTURE_SECONDS
        ])

    def test_start_gate_detects_green_lamps_only_inside_the_verified_region(self):
        image = Image.new("RGB", (1024, 768), (0, 0, 0))
        for y in range(100, 108):
            for x in range(280, 286):
                image.putpixel((x, y), (0, 240, 20))
        image.putpixel((800, 200), (0, 255, 0))
        self.assertEqual(race_start_lamp_pixel_counts(image), (0, 48))
        self.assertEqual(race_start_signal_phase(0, 48), "green")
        self.assertEqual(race_start_signal_phase(0, 0), "dark")
        self.assertEqual(race_start_signal_phase(237, 0), "other")
        image.putpixel((282, 102), (240, 10, 10))
        red, green = race_start_lamp_pixel_counts(image)
        self.assertEqual((red, green), (1, 47))

    def test_micro_initial_course_command_preserves_matched_course_schedule(self):
        command, _, capture_second = race_command(
            Path("/read-only/reference.iso"),
            "initial",
            select_micro=True,
        )
        windows = [command[index:index + 4] for index in range(len(command) - 3)]
        self.assertIn(["--click-after", "85", "466", "373"], windows)
        self.assertIn(["--click-after", "88", "466", "373"], windows)
        pairs = [command[index:index + 2] for index in range(len(command) - 1)]
        self.assertIn(["--capture-at", "115"], pairs)
        self.assertEqual(capture_second, 115)

    def test_visibility_timeline_samples_initial_course_at_bounded_points(self):
        command, _, capture_second = race_command(
            Path("/read-only/reference.iso"),
            "initial",
            select_micro=True,
            visibility_timeline=True,
        )
        captures = [
            command[index + 1]
            for index, argument in enumerate(command[:-1])
            if argument == "--capture-at"
        ]
        self.assertEqual(captures, ["84", "90", "95", "106", "109", "112", "115", "117"])
        self.assertEqual(capture_second, 115)

    def test_selection_attempt_metadata_marks_label_as_unverified(self):
        self.assertIsNone(selection_attempt_metadata(False, Path("/not-used")))
        with tempfile.TemporaryDirectory() as temp_dir:
            run_dir = Path(temp_dir)
            screenshot = run_dir / "picker-90s.png"
            screenshot.write_bytes(b"isolated picker screenshot")
            metadata = selection_attempt_metadata(True, run_dir)
            self.assertIsNotNone(metadata)
            self.assertEqual(metadata["expected_label"], "Micro")
            self.assertEqual(metadata["expected_model_row"], 0)
            self.assertTrue(metadata["label_requires_visual_confirmation"])
            self.assertEqual(
                metadata["picker_screenshot_sha256"],
                hashlib.sha256(screenshot.read_bytes()).hexdigest(),
            )


if __name__ == "__main__":
    unittest.main()
