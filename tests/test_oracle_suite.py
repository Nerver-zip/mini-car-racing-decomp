"""The suite may certify only complete positive results from the current invocation."""
from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from analysis.qa_harness import drive_oracle as drive, oracle_suite as suite
from analysis.qa_harness.drive_events import observe
from analysis.qa_harness.scenario import load_scenario_file


class SuiteTest(unittest.TestCase):
    def test_lunar_and_local_windows_are_required(self):
        from analysis.qa_harness import championship_local
        required = suite.PROFILES["certification"]
        self.assertEqual(set(suite.LUNAR.values()), {36, 37, 38, 39})
        self.assertEqual(set(suite.CHAMPIONSHIP_LOCAL), set(championship_local.CASES))
        self.assertEqual(set(championship_local.CASES.values()),
                         {(level, n) for level in ("easy", "medium", "hard") for n in range(1, 5)})
        self.assertEqual(set(suite.CHAMPIONSHIP_LEDGER),
                         {f"championship-ledger-{n}-{level}" for n in range(5)
                          for level in ("easy", "medium", "hard")} |
                         {"championship-ledger-0-easy-seed10041", "championship-ledger-0-easy-seed20000",
                          "championship-ledger-4-easy-events"})
        self.assertIn("test_circuit_ledger.py", suite.SYNTHETIC)
        self.assertIn("championship-pickups", suite.MATRIX["Championship rules"])
        self.assertEqual(required.count("championship-pickups"), 1)
        self.assertIn("championship-shopping", suite.MATRIX["Championship rules"])
        self.assertIn("championship-profiles", suite.MATRIX["Championship rules"])
        self.assertIn("championship-easy-league1-shopping", suite.MATRIX["Championship restore"])
        self.assertIn("mcr_championship_shopping_tests", suite.SYNTHETIC)
        self.assertIn("championship-flight", suite.MATRIX["Championship Moon"])
        self.assertIn("mcr_championship_flight_tests", suite.SYNTHETIC)
        self.assertEqual(set(suite.CHAMPIONSHIP_LEAGUE.values()), {
            "single-easy", "local-2-easy", "local-4-hard", "moon-win", "moon-loss",
            "cancel-single", "cancel-local-2"})
        self.assertEqual({n for _, n in suite.CHAMPIONSHIP.values()}, set(range(8)))
        for group in ("Championship Moon", "Championship local", "Championship ledger",
                      "Championship restore", "Championship leagues"):
            for case in suite.MATRIX[group]:
                self.assertEqual(required.count(case), 1)
        first, second = championship_local.streams(championship_local.NAME)
        def keys(spans, tick):
            return next((m for start, stop, m in spans if start <= tick < stop), 0)
        self.assertEqual(next(t for t in range(championship_local.END + 1)
                              if keys(first, t) != keys(second, t)), 390)

    def test_independent_local_keyboard_channels(self):
        from analysis.qa_harness import championship_frames, championship_local as local
        from analysis.qa_harness.circuit_launch import expand_keys
        for case, (_, count) in local.CASES.items():
            with self.subTest(case=case):
                raw = expand_keys(local.END, local.keyboard_channels(case), 3)
                packed = [0] * (local.END + 1)
                for start, stop, word in championship_frames.packed_inputs(case):
                    for t in range(start, min(stop, local.END + 1)):
                        packed[t] |= word
                self.assertEqual(packed, [a | (b << 16) | (c << 24) for a, b, c in raw])
                for _, (x, y, w, h) in championship_frames.regions(count):
                    self.assertTrue(0 <= x < x+w <= 640 and 0 <= y < y+h <= 480)
                commands = expand_keys(local.END, local.streams(case), count)
                self.assertEqual(len(set(zip(*commands))), count)
                self.assertTrue(all(not any(row) for row in commands[:360]))
                for row, (a, b, c) in zip(commands, raw, strict=True):
                    drivers = [a, b & 63, c & 63, (b >> 6) | ((c >> 6) << 2)]
                    self.assertEqual(drivers, row + [0] * (4 - count))
                self.assertTrue(all(commands[-1]))

    def test_championship_panels_require_identity_and_order(self):
        from analysis.qa_harness.championship_finish import AWARDS, GARAGE, verify_panels
        ranking = [(r[0], r[-1]) for r in AWARDS]
        verify_panels(AWARDS, ranking, [GARAGE])
        wrong = list(AWARDS)
        wrong[0], wrong[1] = (6, *wrong[0][1:]), (7, *wrong[1][1:])
        with self.assertRaisesRegex(ValueError, "ordered race awards"):
            verify_panels(wrong, ranking, [GARAGE])
        with self.assertRaisesRegex(ValueError, "rating order"):
            verify_panels(AWARDS, ranking[:-2] + ranking[-2:][::-1], [GARAGE])
        with self.assertRaisesRegex(ValueError, "next garage"):
            verify_panels(AWARDS, ranking, [(3700, *GARAGE[1:])])

    def test_maneuver_must_occur_in_the_reference(self):
        row = argparse.Namespace(speed_f64=-0.25, throttle_target=1, throttle_smoothed=1,
                                 grip_state=1, steer_target=-1)
        rows = [row] * 224
        with self.assertRaisesRegex(ValueError, "missing forward"):
            observe("c24_reverse", rows)
        rows.append(argparse.Namespace(speed_f64=0.2, grip_state=1))
        self.assertEqual(observe("c24_reverse", rows), dict(reverse=223, forward=224))
        row.throttle_smoothed = 0
        with self.assertRaisesRegex(ValueError, "missing reverse"):
            observe("c24_reverse", rows)

    def test_return_needs_route_fields_and_no_lap_or_progress(self):
        def sample(crossing, lap=0, progress=0):
            return argparse.Namespace(route_magic=drive.ROUTE_MAGIC, signed_lap=lap,
                                      checkpoint=progress, segment_kind=2,
                                      crossing_flag=crossing, finish_lock=0)
        case = "route-c0_start_return"
        rows = [sample(1), sample(0)]
        self.assertEqual(observe(case, rows), {"start": 0, "return": 1})
        for bad in [sample(0, lap=1), sample(0, progress=1)]:
            with self.assertRaisesRegex(ValueError, "unexpected lap advance"):
                observe(case, rows + [bad])
        with self.assertRaisesRegex(ValueError, "missing return"):
            observe(case, rows[:1])
        rows[0].route_magic = 0
        with self.assertRaisesRegex(ValueError, "RTE1"):
            observe(case, rows)

    def test_missing_and_filtered_can_never_certify(self):
        with tempfile.TemporaryDirectory() as tmp:
            args = argparse.Namespace(profile="certification", root=Path(tmp), build=Path(tmp), case=["n1"])
            r = suite.run_suite(args)
            self.assertEqual((r["status"], r["invalid"], r["completed"]), ("INVALID", 1, 0))
            self.assertFalse(r["certified"])
            with patch.object(suite, "evaluate", side_effect=lambda *_: dict(status="PASS")):
                args.case = list(suite.PROFILES["certification"])
                self.assertFalse(suite.run_suite(args)["certified"])
                args.case = None
                self.assertTrue(suite.run_suite(args)["certified"])
                args.profile = "cached"
                self.assertFalse(suite.run_suite(args)["certified"])
            for args.case in (["n1", "n1"], ["unknown"]):
                with self.assertRaises(ValueError):
                    suite.run_suite(args)

    def test_readiness_dependencies_cannot_be_hidden_by_a_filter(self):
        required = set(suite.PROFILES["certification"])
        self.assertEqual(required, set().union(*suite.MATRIX.values()))
        self.assertEqual(len(required), len(suite.PROFILES["certification"]))
        rows = [dict(case=n, status="PASS") for n in required if n != "n3-busy"]
        for status in ("INVALID", "DIVERGED"):
            coverage = suite.coverage(rows + [dict(case="n3-busy", status=status)])
            for key in ("H4", "H5", "N3", "N4", "E1", "E4"):
                self.assertEqual(coverage[key]["missing"], ["n3-busy"])
            self.assertEqual(coverage["N1"]["missing"], [])
        for check in suite.RESTART:
            incomplete = suite.coverage([row for row in rows if row["case"] != check])
            self.assertIn(check, incomplete["N4"]["missing"])
            self.assertIn(check, incomplete["H5"]["missing"])

    def test_invalid_has_priority_and_keeps_first_failure(self):
        args = argparse.Namespace(profile="cached", case=["r20", "r225", "n1"])
        results = [dict(status="DIVERGED", first_divergence=dict(tick=620)), ValueError("stale"), dict(status="PASS")]
        with patch.object(suite, "evaluate", side_effect=results):
            r = suite.run_suite(args)
        self.assertEqual((r["status"], r["completed"], r["passed"], r["invalid"]), ("INVALID", 2, 1, 1))
        self.assertEqual(r["reports"][0]["first_divergence"]["tick"], 620)
        self.assertEqual(r["reports"][1]["reason"], "stale")

    def test_no_synthetic_skip_can_pass(self):
        run = argparse.Namespace(returncode=0, stdout="", stderr="OK (skipped=1)")
        with patch.object(suite.subprocess, "run", return_value=run):
            with self.assertRaisesRegex(ValueError, "skipped"):
                suite.synthetic("test_state_oracle.py", Path("."))

    def test_dat_identity_cache(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(drive, "DAT_SHA", hashlib.sha256(b"data").hexdigest()):
            path = Path(tmp) / "file"
            path.write_bytes(b"data")
            drive.verify_dat(path)
            before = drive._verify_dat.cache_info().hits
            drive.verify_dat(path)
            self.assertEqual(drive._verify_dat.cache_info().hits, before+1)
            replacement = path.with_name("other")
            replacement.write_bytes(b"fake")
            replacement.replace(path)
            with self.assertRaisesRegex(ValueError, "canonical"):
                drive.verify_dat(path)

    def test_new_scenarios_preserve_original_approaches(self):
        base = suite.REPO_ROOT / "analysis/qa_harness/scenarios"
        for old, new in (("c4_bounce_full", "c4_bounce_recovery"), ("c3_drift_lean", "c3_drift_recovery")):
            start, end = (load_scenario_file(base / (name+".json")) for name in (old, new))
            self.assertEqual(start.spans, end.spans[:-1])
            self.assertEqual((start.model, start.course, start.variant), (end.model, end.course, end.variant))
            self.assertEqual(end.spans[-1].start_tick, start.max_sim_ticks)
            self.assertEqual(end.spans[-1].end_tick, end.max_sim_ticks)
            self.assertGreater(end.max_sim_ticks, start.max_sim_ticks)


if __name__ == "__main__":
    unittest.main()
