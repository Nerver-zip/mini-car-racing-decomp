#!/usr/bin/env python3
"""Tests for sampled MCR-10 input timing summaries."""
from __future__ import annotations

import importlib.util
import unittest
from pathlib import Path

SCRIPT = Path(__file__).with_name("analyze_mcr10_telemetry.py")
spec = importlib.util.spec_from_file_location("mcr10_telemetry", SCRIPT)
assert spec and spec.loader
analyzer = importlib.util.module_from_spec(spec)
spec.loader.exec_module(analyzer)


class ObservedInputTimingTest(unittest.TestCase):
    def test_reports_observation_brackets_without_inventing_apply_ticks(self) -> None:
        samples = [
            {"tick": 10, "throttle_control": 0.0, "steering_control": 0.0,
             "t_epoch_ns": 1_000_000_000},
            {"tick": 10, "throttle_control": 1.0, "steering_control": 0.0,
             "t_epoch_ns": 1_010_000_000},
            {"tick": 17, "throttle_control": 1.0, "steering_control": 0.0,
             "t_epoch_ns": 1_020_000_000},
            {"tick": 20, "throttle_control": 0.0, "steering_control": -1.0,
             "t_epoch_ns": 1_030_000_000},
        ]

        result = analyzer.observed_input_timing(samples)

        self.assertEqual(result["sample_pair_count"], 3)
        self.assertEqual(result["same_tick_pair_count"], 1)
        self.assertEqual(result["tick_gap_at_least_2_count"], 2)
        self.assertAlmostEqual(result["tick_gap_at_least_2_fraction"], 2 / 3)
        self.assertEqual(result["sampled_control_transition_count"], 2)
        self.assertEqual(
            result["sampled_control_transitions"][0],
            {
                "previous_sample_index": 0,
                "first_new_sample_index": 1,
                "previous_tick": 10,
                "first_new_tick": 10,
                "tick_delta": 0,
                "previous_controls": [0.0, 0.0],
                "new_controls": [1.0, 0.0],
                "observation_gap_ms": 10.0,
            },
        )
        self.assertEqual(
            result["sampled_control_transitions"][1]["previous_tick"], 17)
        self.assertEqual(
            result["sampled_control_transitions"][1]["first_new_tick"], 20)

    def test_handles_single_sample_without_polling_intervals(self) -> None:
        result = analyzer.observed_input_timing([
            {"tick": 3, "throttle_control": 0.0, "steering_control": 0.0},
        ])

        self.assertEqual(result["sample_pair_count"], 0)
        self.assertIsNone(result["median_tick_gap"])
        self.assertIsNone(result["maximum_tick_gap"])
        self.assertEqual(result["sampled_control_transition_count"], 0)


if __name__ == "__main__":
    unittest.main()
