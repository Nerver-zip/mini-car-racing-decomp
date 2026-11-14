#!/usr/bin/env python3
"""Deterministic fixtures for the MCR-10 Wine process identity filter."""
from __future__ import annotations

import importlib.util
import struct
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).with_name("capture_mcr10_start_state.py")
spec = importlib.util.spec_from_file_location("mcr10_probe", SCRIPT)
assert spec and spec.loader
probe = importlib.util.module_from_spec(spec)
spec.loader.exec_module(probe)


class CandidateIdentityTest(unittest.TestCase):
    def test_accepts_only_game_in_new_dedicated_run_directory(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp) / "followup"
            root.mkdir()
            old_run = root / "old-run"
            old_run.mkdir()
            new_run = root / "new-run"
            new_run.mkdir()
            prefix = Path(temp) / "wine-mcr03"
            env = {
                "WINEPREFIX": str(prefix),
                "MCR03_RUN_DIR": str(new_run),
            }
            baseline = {old_run.resolve()}
            self.assertTrue(probe.matches_game_candidate(
                "AsphaltDuell.ex", "Y:\\AsphaltDuell.exe", env,
                prefix, root, baseline,
            ))
            self.assertFalse(probe.matches_game_candidate(
                "AsphaltDuell.ex", "Y:\\AsphaltDuell.exe",
                {"WINEPREFIX": str(prefix)}, prefix, root, baseline,
            ))
            self.assertFalse(probe.matches_game_candidate(
                "AsphaltDuell.ex", "Y:\\AsphaltDuell.exe",
                {"WINEPREFIX": str(prefix), "MCR03_RUN_DIR": str(old_run)},
                prefix, root, baseline,
            ))
            self.assertFalse(probe.matches_game_candidate(
                "AsphaltDuell.ex", "Y:\\AsphaltDuell.exe",
                {"WINEPREFIX": str(Path(temp) / "other-prefix"),
                 "MCR03_RUN_DIR": str(new_run)},
                prefix, root, baseline,
            ))
            self.assertFalse(probe.matches_game_candidate(
                "AsphaltDuell.ex", "wine explorer", env,
                prefix, root, baseline,
            ))
            self.assertFalse(probe.matches_game_candidate(
                "explorer.exe", "explorer Y:\\AsphaltDuell.exe", env,
                prefix, root, baseline,
            ))

    def test_start_sample_decodes_current_fields_without_seed_time_claim(self) -> None:
        coordinator = 0x001F7000
        sample = probe.decode_start_configuration_sample(
            coordinator,
            struct.pack("<i", 1),
            struct.pack("<i", 3),
            struct.pack("<8i", *range(8)),
        )
        self.assertEqual(sample["start_selector_3034_at_sample"], 1)
        self.assertEqual(sample["profile_index_33a4_at_sample"], 3)
        self.assertEqual(sample["coordinator_slot_map_337c_at_sample"], list(range(8)))
        self.assertEqual(sample["sample_phase"],
                         "first_observed_coordinator_tick_gt_0_after_scan")
        self.assertIn("does not establish the pre-copy map",
                      sample["sample_time_boundary"])
        self.assertEqual(sample["start_selector_3034_field_address"], "0x001FA034")
        self.assertEqual(sample["profile_index_33a4_field_address"], "0x001FA3A4")
        self.assertEqual(sample["coordinator_slot_map_337c_field_address"], "0x001FA37C")

    def test_incomplete_start_sample_reads_remain_unknown(self) -> None:
        sample = probe.decode_start_configuration_sample(
            0x1000, b"bad", None, b"short")
        self.assertIsNone(sample["start_selector_3034_at_sample"])
        self.assertIsNone(sample["profile_index_33a4_at_sample"])
        self.assertIsNone(sample["coordinator_slot_map_337c_at_sample"])
        self.assertIsNone(sample["start_selector_3034_raw_hex"])
        self.assertIsNone(sample["coordinator_slot_map_337c_raw_hex"])

    def test_verified_menu_route_and_bounded_worst_case(self) -> None:
        clicks, start, route = probe.build_clicks(11, 2)
        self.assertIn(["--key-hold-after", "60", "Return", "100"],
                      [clicks[index:index + 4]
                       for index, value in enumerate(clicks)
                       if value == "--key-hold-after"])
        self.assertEqual(
            [(item["runner_second"], item["action"]) for item in route],
            [(126, ">>"), (128, ">>"), (130, ">")],
        )
        self.assertEqual(start, 138)
        max_start = probe.build_clicks(34, 7)[1]
        max_capture = max_start + 8
        max_timeout = max_capture + 3
        self.assertEqual(max_start, 167)
        self.assertEqual(max_capture, 175)
        self.assertLessEqual(max_capture, 180)  # runner --capture-at limit
        self.assertLessEqual(max_timeout, 185)  # runner runtime limit

    def test_late_camera_deadline_uses_inner_action_clock(self) -> None:
        action_clock_started_at = 1234.5
        self.assertAlmostEqual(
            probe.late_camera_deadline(action_clock_started_at, 146), 1380.2)
        with tempfile.TemporaryDirectory() as temp:
            run_dir = Path(temp)
            (run_dir / "action-clock-start-monotonic-ns").write_text(
                "1234500000000\n", encoding="ascii")
            self.assertEqual(probe.read_action_clock_start(run_dir), 1234.5)
            (run_dir / "action-clock-start-monotonic-ns").write_text(
                "not-a-clock\n", encoding="ascii")
            self.assertIsNone(probe.read_action_clock_start(run_dir))


if __name__ == "__main__":
    unittest.main()
