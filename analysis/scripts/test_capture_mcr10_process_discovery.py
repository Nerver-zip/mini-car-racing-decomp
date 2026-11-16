#!/usr/bin/env python3
"""Deterministic fixtures for the MCR-10 Wine process identity filter."""
from __future__ import annotations

import importlib.util
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

SCRIPT = Path(__file__).with_name("capture_mcr10_start_state.py")
sys.path.insert(0, str(SCRIPT.parent))
spec = importlib.util.spec_from_file_location("mcr10_probe", SCRIPT)
assert spec and spec.loader
probe = importlib.util.module_from_spec(spec)
spec.loader.exec_module(probe)
TRACE_SCRIPT = Path(__file__).with_name("mcr10-winedbg-seed-trace.py")
trace_spec = importlib.util.spec_from_file_location("mcr10_seed_trace", TRACE_SCRIPT)
assert trace_spec and trace_spec.loader
trace_probe = importlib.util.module_from_spec(trace_spec)
trace_spec.loader.exec_module(trace_probe)


class CandidateIdentityTest(unittest.TestCase):
    def test_in_runner_process_id_comes_from_exact_wine_creation_log(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            wine_log = Path(temp) / "wine.log"
            wine_log.write_text(
                '00dc:trace:process:NtCreateUserProcess '
                'L"\\\\??\\\\Y:\\\\AsphaltDuell.exe" image '
                'L"Y:\\\\AsphaltDuell.exe" pid 00ec tid 00f0 handles 0xe0/0xe4\n',
                encoding="utf-8",
            )
            with patch.object(
                trace_probe.subprocess, "run",
                side_effect=AssertionError("WineDbg listing should not be needed"),
            ):
                wpid, line = trace_probe.find_game_wpid(
                    "winedbg", timeout_seconds=0.1, wine_log_path=wine_log)
        self.assertEqual(wpid, "00ec")
        self.assertIn("AsphaltDuell.exe", line)

    def test_in_runner_winedbg_discovery_retries_empty_process_listing(self) -> None:
        empty = SimpleNamespace(returncode=0, stdout="explorer.exe\n", stderr="")
        found = SimpleNamespace(
            returncode=0,
            stdout="000000ec 4 'Y:\\AsphaltDuell.exe'\n",
            stderr="",
        )
        with patch.object(
            trace_probe.subprocess, "run", side_effect=(empty, found)
        ) as run:
            self.assertEqual(
                trace_probe.find_game_wpid("winedbg", timeout_seconds=1.0),
                ("000000ec", "000000ec 4 'Y:\\AsphaltDuell.exe'"),
            )
        self.assertEqual(run.call_count, 2)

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
            [(item["runner_second"], item["action"]) for item in route[:8]],
            [
                (60, "dismiss-trailer"),
                (76, "single-player"),
                (80, "single-player"),
                (86, "game-mode-selection"),
                (94, "Zeitfahren"),
                (100, "vehicle-selection"),
                (110, "select-model-row"),
                (113, "select-model-row"),
            ],
        )
        self.assertEqual(
            [(item["runner_second"], item["action"])
             for item in route if item["action"] in {">>", ">"}],
            [(126, ">>"), (128, ">>"), (130, ">")],
        )
        self.assertIn((120, "enter-course-selector"),
                      [(item["runner_second"], item["action"]) for item in route])
        self.assertEqual(route[-1]["action"], "confirm-start")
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

    def test_seed_trace_targets_dispatch_branches_and_first_update(self) -> None:
        commands = probe.seed_trace_gdb_commands(12345)
        for marker in (
            "target remote localhost:12345",
            "break *0x41aec8",
            "break *0x421f8e",
            "break *0x422244",
            "break *0x422249",
            "break *0x4224bd",
            "break *0x4224c2",
            "break *0x422cb8",
            "break *0x422cbd",
            "break *0x41af9d",
            "break *0x420063",
            "break *0x42006a",
            "break *0x4201b0",
            "tbreak *$mcr10_first_update_return",
            "MCR10_MODE_DISPATCH_ENTRY",
            "MCR10_MODE_1_5_6_SEED_CALL",
            "MCR10_MODE_3_SEED_CALL",
            "MCR10_MODE_7_8_9_SEED_CALL",
            "MCR10_DRIVER_TO_START_SLOT_DESCRIPTOR_BEFORE_COPY_CONSUMPTION",
            "MCR10_COPIED_DRIVER_TO_START_SLOT_DESCRIPTOR",
            "MCR10_FIRST_UPDATE_PRE",
            "MCR10_PRE_MODEL_CORRECTION",
            "MCR10_POST_MODEL_CORRECTION",
            "MCR10_FIRST_UPDATE_POST",
        ):
            self.assertIn(marker, commands)
        self.assertNotIn("  finish\n", commands)

    def test_seed_trace_uses_dispatch_coordinator_for_branch_context(self) -> None:
        commands = probe.seed_trace_gdb_commands(12345)
        self.assertIn("set $mcr10_dispatch_coordinator = $mcr_coord", commands)
        self.assertIn("set $mcr10_dispatch_selector = *(int*)($mcr_coord+0x3034)", commands)
        self.assertIn(
            "set $mcr_coord = $mcr10_dispatch_coordinator\n"
            "  set $mcr_seed_descriptor = *(unsigned int*)($esp+4)\n"
            "  printf \"MCR10_MODE_3_SEED_CALL pc=%#x coordinator=%#x selector_at_dispatch=%d",
            commands,
        )
        self.assertNotIn(
            "MCR10_MODE_3_SEED_CALL pc=%#x coordinator=%#x selector=%d",
            commands,
        )

    def test_seed_trace_output_accepts_each_selector_branch(self) -> None:
        common = (
            "MCR10_GDB_ARMED",
            "MCR10_MODE_DISPATCH_ENTRY",
            "MCR10_MODE_INITIALIZER_JOIN",
            "MCR10_PRE_MODEL_CORRECTION",
            "MCR10_POST_MODEL_CORRECTION",
            "MCR10_FIRST_UPDATE_PRE",
            "MCR10_FIRST_UPDATE_POST",
            "MCR10_TRACE_COMPLETE=1",
        )
        branches = (
            ("MCR10_MODE_1_5_6_SEED_CALL", "MCR10_POST_SEED"),
            ("MCR10_MODE_3_SEED_CALL", "MCR10_MODE_3_POST_SEED"),
            ("MCR10_MODE_7_8_9_SEED_CALL", "MCR10_MODE_7_8_9_POST_SEED"),
        )
        for branch in branches:
            with self.subTest(branch=branch):
                output = "\n".join((*common, *branch))
                self.assertEqual(probe.validate_seed_trace_output(output), [])

        missing_branch = probe.validate_seed_trace_output("\n".join(common))
        self.assertEqual(missing_branch, [
            "one branch-specific FUN_0041fce0 seed call",
        ])
        missing_post = probe.validate_seed_trace_output("\n".join((
            *common, "MCR10_MODE_3_SEED_CALL",
        )))
        self.assertEqual(missing_post, ["MCR10_MODE_3_POST_SEED"])


if __name__ == "__main__":
    unittest.main()
