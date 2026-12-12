"""Purchased-level guard of the driving comparison (MCR-13 round 19).

The Original snapshot (tick 504) carries the purchased top speed and acceleration. A run whose
garage purchase registered fewer clicks than requested must not be compared at the requested
levels; fun_drive_compare.py reads the levels back from the snapshot and fails closed.
The native dump is replaced by a fake runner, so this test needs no build and no game assets.
"""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "analysis" / "qa_harness"))
from fun_drive_compare import (  # noqa: E402
    check_purchased_armor,
    check_purchased_levels,
    observed_levels,
)

TOP_E3 = "40200420faed03ec"  # model 0, engine 3 (native and Original, MCR-13-UPGRADE-FORMULAS.md)
ACCEL = {  # model 0, engine 3, tire level -> +0x868 bits (tire 4 is the Original's purchase in the
           # run mcr13-t-m0-m3t5-curve, observed 414a69e4; tire 5 is the native value for level 5)
    (3, 0): "40b0de36",
    (3, 2): "4105cab4",
    (3, 4): "414a69e4",
    (3, 5): "4178f802",
}


class FakeDump:
    def __init__(self):
        self.calls = []

    def __call__(self, cmd, input, text, capture_output, check):
        model, engine, tire, armor = (int(v) for v in input.split())
        self.calls.append((model, engine, tire, armor))
        top = TOP_E3 if engine == 3 else f"{engine:016x}"
        accel = ACCEL.get((engine, tire), "00000000")
        line = f"{model} {engine} {tire} {armor} {top} {accel} 60 00000000 0000000000000000 0000000000000000"

        class Result:
            stdout = line + "\n"
        return Result()


class FakeArmorDump:
    """Native dump stand-in: max health (field 6) is model base 60 plus 20 per armor level."""

    def __call__(self, cmd, input, text, capture_output, check):
        model, engine, tire, armor = (int(v) for v in input.split())
        line = f"{model} {engine} {tire} {armor} 0 0 {60 + 20 * armor} 0 0 0"

        class Result:
            stdout = line + "\n"
        return Result()


def snapshot(accel_bits: int) -> dict:
    top = struct.unpack("<d", struct.pack("<Q", int(TOP_E3, 16)))[0]
    return {"top_speed_848": top, "accel_868_bits": accel_bits}


class PurchasedLevelGuardTest(unittest.TestCase):
    def test_observed_tire_four_is_the_only_match_for_requested_three_five(self):
        fake = FakeDump()
        found = observed_levels(snapshot(int("414a69e4", 16)), 0, runner=fake)
        self.assertEqual(found, [(3, 4)])
        self.assertEqual(len(fake.calls), 36)

    def test_requested_levels_match_when_the_snapshot_agrees(self):
        found = check_purchased_levels(snapshot(int("4178f802", 16)), 0, 3, 5, runner=FakeDump())
        self.assertEqual(found, [(3, 5)])

    def test_mismatched_purchase_fails_closed(self):
        with self.assertRaises(SystemExit) as ctx:
            check_purchased_levels(snapshot(int("414a69e4", 16)), 0, 3, 5, runner=FakeDump())
        self.assertIn("[(3, 4)]", str(ctx.exception))

    def test_unknown_snapshot_matches_nothing(self):
        found = observed_levels(snapshot(0x12345678), 0, runner=FakeDump())
        self.assertEqual(found, [])

    def test_armor_level_is_checked_against_max_health(self):
        # Model 0 base health 60 plus 20 per armor level (native dump; snapshot +0x904 = 160 at armor 5).
        self.assertEqual(check_purchased_armor({"max_health_904": 160}, 0, 5, runner=FakeArmorDump()), 160)

    def test_mismatched_armor_fails_closed(self):
        with self.assertRaises(SystemExit) as ctx:
            check_purchased_armor({"max_health_904": 120}, 0, 5, runner=FakeArmorDump())
        self.assertIn("gives max health 160", str(ctx.exception))


if __name__ == "__main__":
    unittest.main()
