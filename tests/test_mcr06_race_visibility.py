import hashlib
import importlib.util
import sys
import tempfile
import unittest
from unittest.mock import patch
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
    summarize_active_race_clock_progression,
)

key_helper_spec = importlib.util.spec_from_file_location(
    "mcr03_x11_key", ROOT / "analysis" / "scripts" / "mcr03-x11-key.py"
)
key_helper = importlib.util.module_from_spec(key_helper_spec)
key_helper_spec.loader.exec_module(key_helper)
race_start_lamp_pixel_counts = key_helper.race_start_lamp_pixel_counts
race_start_signal_phase = key_helper.race_start_signal_phase
race_clock_changed_pixels = key_helper.race_clock_changed_pixels
wait_for_race_start = key_helper.wait_for_race_start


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
            selected_model_row=0,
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

    def test_initial_course_can_capture_canonical_car_acceleration_timeline(self):
        command, environment, capture_second = race_command(
            Path("/read-only/reference.iso"),
            "initial",
            drive_forward=True,
        )
        windows = [command[index:index + 5] for index in range(len(command) - 4)]
        self.assertIn(
            [
                "--key-hold-after-race-start",
                str(DRIVE_FORWARD_GATE_AFTER_SECOND),
                str(DRIVE_FORWARD_GATE_TIMEOUT_SECONDS),
                "Up",
                str(DRIVE_FORWARD_HOLD_MS),
            ],
            windows,
        )
        captures = [
            command[index + 1]
            for index, argument in enumerate(command[:-1])
            if argument == "--capture-at"
        ]
        self.assertEqual(
            captures[-len(DRIVE_TIMELINE_CAPTURE_SECONDS):],
            [str(second) for second in DRIVE_TIMELINE_CAPTURE_SECONDS],
        )
        self.assertEqual(capture_second, DRIVE_TIMELINE_CAPTURE_SECONDS[-1])
        self.assertEqual(environment["MCR03_TIMEOUT_SECONDS"], "136")
        self.assertEqual(environment["MCR03_CAPTURE_DELAY_SECONDS"], "130")

    def test_win32_scancode_drive_method_is_explicit_and_uses_sendinput(self):
        command, _, _ = race_command(
            Path("/read-only/reference.iso"),
            "second-next",
            advance_race_start=True,
            drive_forward=True,
            drive_input_method="win32-scancode",
            selected_model_row=5,
        )
        pairs = [command[index:index + 2] for index in range(len(command) - 1)]
        self.assertIn(
            ["--win32-key-hold-after-race-start", "109"], pairs
        )
        self.assertNotIn(["--key-hold-after-race-start", "109"], pairs)

    def test_kleinwagen_race_command_selects_row_one_and_records_label_capture(self):
        command, _, capture_second = race_command(
            Path("/read-only/reference.iso"),
            "initial",
            selected_model_row=1,
        )
        click_windows = [command[index:index + 4] for index in range(len(command) - 3)]
        pairs = [command[index:index + 2] for index in range(len(command) - 1)]
        self.assertIn(["--click-after", "85", "466", "373"], click_windows)
        self.assertNotIn(["--click-after", "88", "466", "373"], click_windows)
        self.assertIn(["--capture-at", "90"], pairs)
        for second in ("106", "109", "112", "115"):
            self.assertIn(["--capture-at", second], pairs)
        self.assertEqual(capture_second, 115)

    def test_kleinlaster_race_command_selects_row_three_with_right_arrow(self):
        command, _, capture_second = race_command(
            Path("/read-only/reference.iso"),
            "initial",
            selected_model_row=3,
        )
        click_windows = [command[index:index + 4] for index in range(len(command) - 3)]
        pairs = [command[index:index + 2] for index in range(len(command) - 1)]
        self.assertIn(["--click-after", "85", "529", "373"], click_windows)
        self.assertNotIn(["--click-after", "85", "466", "373"], click_windows)
        self.assertIn(["--capture-at", "90"], pairs)
        self.assertEqual(capture_second, 115)

    def test_transporter_race_command_selects_row_four_with_two_right_arrows(self):
        command, _, capture_second = race_command(
            Path("/read-only/reference.iso"),
            "initial",
            selected_model_row=4,
        )
        click_windows = [command[index:index + 4] for index in range(len(command) - 3)]
        pairs = [command[index:index + 2] for index in range(len(command) - 1)]
        self.assertIn(["--click-after", "85", "529", "373"], click_windows)
        self.assertIn(["--click-after", "88", "529", "373"], click_windows)
        self.assertIn(["--capture-at", "90"], pairs)
        self.assertEqual(capture_second, 115)

    def test_projected_body_trace_keeps_initial_active_race_gate_bounded(self):
        command, environment, capture_second = race_command(
            Path("/read-only/reference.iso"),
            "initial",
            trace_map_call_entry=True,
            trace_projected_body=True,
            map_call_entry_after_runner_second=118,
        )
        pairs = [command[index:index + 2] for index in range(len(command) - 1)]
        self.assertIn(["--trace-map-call-after-active-race", "118"], pairs)
        self.assertEqual(capture_second, 130)
        self.assertEqual(environment["MCR08_PROJECTED_BODY_TRACE"], "1")
        self.assertEqual(environment["MCR07_SCENE_ARRAY_TRACE"], "0")
        self.assertEqual(environment["MCR03_TIMEOUT_SECONDS"], "185")
        self.assertEqual(environment["MCR03_CAPTURE_DELAY_SECONDS"], "130")

    def test_multi_race_command_shifts_race_gate_after_three_picker_clicks(self):
        command, environment, capture_second = race_command(
            Path("/read-only/reference.iso"),
            "initial",
            selected_model_row=5,
        )
        click_windows = [command[index:index + 4] for index in range(len(command) - 3)]
        pairs = [command[index:index + 2] for index in range(len(command) - 1)]
        for second in ("85", "88", "91"):
            self.assertIn(["--click-after", second, "529", "373"], click_windows)
        self.assertIn(["--capture-at", "93"], pairs)
        self.assertIn(["--click-after", "95", "438", "432"], click_windows)
        self.assertEqual(capture_second, 118)
        self.assertEqual(environment["MCR03_CAPTURE_DELAY_SECONDS"], "121")
        for second in ("109", "112", "115", "118"):
            self.assertIn(["--capture-at", second], pairs)

    def test_hengst_row_selection_keeps_all_delayed_captures_bounded(self):
        command, environment, capture_second = race_command(
            Path("/read-only/reference.iso"),
            "initial",
            selected_model_row=7,
        )
        click_windows = [command[index:index + 4] for index in range(len(command) - 3)]
        pairs = [command[index:index + 2] for index in range(len(command) - 1)]
        for second in ("85", "88", "91", "94", "97"):
            self.assertIn(["--click-after", second, "529", "373"], click_windows)
        self.assertIn(["--capture-at", "99"], pairs)
        self.assertIn(["--click-after", "101", "438", "432"], click_windows)
        self.assertEqual(capture_second, 124)
        self.assertEqual(environment["MCR03_CAPTURE_DELAY_SECONDS"], "127")
        self.assertEqual(environment["MCR03_TIMEOUT_SECONDS"], "129")
        for second in ("115", "118", "121", "124"):
            self.assertIn(["--capture-at", second], pairs)

    def test_active_race_clock_requires_two_successive_changed_intervals(self):
        unchanged = Image.new("RGB", (1024, 768), (0, 0, 0))
        advanced = unchanged.copy()
        for x in range(520, 528):
            advanced.putpixel((x, 45), (255, 255, 255))
        stopped = advanced.copy()
        restarted = unchanged.copy()

        self.assertEqual(
            summarize_active_race_clock_progression(
                [unchanged, advanced, stopped, restarted]
            )["passed"],
            False,
        )
        self.assertTrue(
            summarize_active_race_clock_progression(
                [unchanged, advanced, unchanged, advanced]
            )["passed"]
        )

    def test_start_gate_detects_green_lamps_only_inside_the_verified_region(self):
        image = Image.new("RGB", (1024, 768), (0, 0, 0))
        for y in range(115, 123):
            for x in range(300, 306):
                image.putpixel((x, y), (0, 240, 20))
        image.putpixel((800, 200), (0, 255, 0))
        self.assertEqual(race_start_lamp_pixel_counts(image), (0, 48))
        self.assertEqual(race_start_signal_phase(0, 48), "green")
        self.assertEqual(race_start_signal_phase(0, 0), "dark")
        self.assertEqual(race_start_signal_phase(237, 0), "dark")
        self.assertEqual(race_start_signal_phase(237, 47), "green")
        image.putpixel((302, 117), (240, 10, 10))
        red, green = race_start_lamp_pixel_counts(image)
        self.assertEqual((red, green), (1, 47))

    def test_race_clock_gate_counts_only_changes_in_the_active_time_digits(self):
        before = Image.new("RGB", (1024, 768), (0, 0, 0))
        clock_update = before.copy()
        outside_update = before.copy()
        for index in range(12):
            clock_update.putpixel((520 + index, 45), (255, 255, 255))
        for index in range(20):
            outside_update.putpixel((20 + index, 45), (255, 255, 255))

        self.assertEqual(race_clock_changed_pixels(before, clock_update), 12)
        self.assertEqual(race_clock_changed_pixels(before, outside_update), 0)
        self.assertEqual(race_clock_changed_pixels(before, Image.new("RGB", (320, 240))), 0)

    def test_race_start_clock_sampling_does_not_alias_a_one_second_display_tick(self):
        self.assertGreater(key_helper.RACE_CLOCK_SAMPLE_INTERVAL_SECONDS, 1.0)
        self.assertGreater(
            key_helper.RACE_CLOCK_TIMEOUT_SECONDS,
            key_helper.RACE_CLOCK_SAMPLE_INTERVAL_SECONDS * 2,
        )

    def test_race_start_gate_shares_timeout_with_active_clock_confirmation(self):
        monotonic_values = iter([0.0, 0.0, 0.0, 0.0, 0.0, 2.0, 3.0])
        phases = iter(["green", "green", "dark", "dark"])
        image = Image.new("RGB", (1024, 768), (0, 0, 0))
        with (
            patch.object(key_helper.time, "monotonic", side_effect=lambda: next(monotonic_values)),
            patch.object(key_helper.time, "sleep"),
            patch.object(key_helper, "capture_root_window", return_value=image),
            patch.object(key_helper, "race_start_lamp_pixel_counts", return_value=(0, 48)),
            patch.object(key_helper, "race_start_signal_phase", side_effect=lambda _red, _green: next(phases)),
            patch.object(
                key_helper,
                "wait_for_active_race_clock",
                return_value=(0.5, [12, 13]),
            ) as active_clock,
        ):
            elapsed, green_pixels, clock_elapsed, changes = wait_for_race_start(3.5)

        self.assertEqual(active_clock.call_args.args, (1.5,))
        self.assertEqual((elapsed, green_pixels, clock_elapsed, changes), (3.0, 48, 0.5, [12, 13]))

    def test_micro_initial_course_command_preserves_matched_course_schedule(self):
        command, _, capture_second = race_command(
            Path("/read-only/reference.iso"),
            "initial",
            selected_model_row=0,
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
            selected_model_row=0,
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
            screenshot = run_dir / "picker-90s.ppm"
            screenshot.write_bytes(b"isolated picker screenshot")
            metadata = selection_attempt_metadata(0, run_dir)
            self.assertIsNotNone(metadata)
            self.assertEqual(metadata["expected_label"], "Micro")
            self.assertEqual(metadata["expected_model_row"], 0)
            self.assertTrue(metadata["label_requires_visual_confirmation"])
            kleinwagen = selection_attempt_metadata(1, run_dir)
            self.assertEqual(kleinwagen["expected_label"], "Kleinwagen")
            self.assertEqual(kleinwagen["expected_model_row"], 1)
            self.assertEqual(
                kleinwagen["selection_action"], "1 left arrow from picker row 2"
            )
            kleinlaster = selection_attempt_metadata(3, run_dir)
            self.assertEqual(kleinlaster["expected_label"], "Kleinlaster")
            self.assertEqual(kleinlaster["expected_model_row"], 3)
            self.assertEqual(
                kleinlaster["selection_action"], "1 right arrow from picker row 2"
            )
            transporter = selection_attempt_metadata(4, run_dir)
            self.assertEqual(transporter["expected_label"], "Transporter")
            self.assertEqual(transporter["expected_model_row"], 4)
            self.assertEqual(
                transporter["selection_action"], "2 right arrows from picker row 2"
            )
            shifted_screenshot = run_dir / "picker-93s.ppm"
            shifted_screenshot.write_bytes(b"shifted picker screenshot")
            multi = selection_attempt_metadata(5, run_dir)
            self.assertEqual(multi["expected_label"], "Multi")
            self.assertEqual(multi["picker_capture_second"], 93)
            self.assertEqual(
                multi["selection_action"], "3 right arrows from picker row 2"
            )
            self.assertEqual(
                metadata["picker_screenshot_sha256"],
                hashlib.sha256(screenshot.read_bytes()).hexdigest(),
            )


if __name__ == "__main__":
    unittest.main()
