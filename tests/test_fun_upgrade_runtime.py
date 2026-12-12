"""Asset-free checks for the MCR-13 purchased-upgrade runtime driver and decoder."""

from __future__ import annotations

import pathlib
import re
import struct
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from analysis.qa_harness.fun_duel_run import build_route  # noqa: E402
from analysis.qa_harness.fun_upgrade_runtime import (  # noqa: E402
    CAR_BASE,
    CAR_LEN,
    build_clicks,
    build_named_clicks,
    decode_upgrade_car,
    delay_menu_clicks,
)

MOTOR = (203, 193)
TIRE = (184, 106)
ARMOR = (330, 97)
GARAGE = (170, 441)
GARAGE_EXIT = (596, 456)


class BuildClicksTest(unittest.TestCase):
    def test_slow_startup_shifts_all_menu_steps_together(self) -> None:
        route = build_named_clicks(0, 0, 0, 5, gap=5)
        self.assertEqual(delay_menu_clicks(route, 0), route)
        self.assertEqual(delay_menu_clicks(route, 200),
                         [(t + 200, x, y, screen) for t, x, y, screen in route])
        for invalid in (-1, 781 - route[-1][0]):
            with self.assertRaises(ValueError):
                delay_menu_clicks(route, invalid)

    def test_schedule_is_increasing_and_ends_with_start(self) -> None:
        clicks = build_clicks(2, 3, 2, 5)
        times = [t for t, _, _ in clicks]
        self.assertEqual(times, sorted(times))
        self.assertEqual(clicks[-1][1:], (443, 449))

    def test_purchase_counts_and_order(self) -> None:
        clicks = build_clicks(0, 2, 3, 5, gap=4)
        xy = [(x, y) for _, x, y in clicks]
        self.assertEqual(xy.count(MOTOR), 2)
        self.assertEqual(xy.count(TIRE), 3)
        self.assertEqual(xy.count(ARMOR), 5)
        garage_at = xy.index(GARAGE)
        exit_at = xy.index(GARAGE_EXIT)
        purchases = [i for i, p in enumerate(xy) if p in (MOTOR, TIRE, ARMOR)]
        self.assertTrue(all(garage_at < i < exit_at for i in purchases))
        # Motor levels first, then tires, then armor (the garage column order).
        first = [p for p in xy[garage_at + 1:exit_at]]
        self.assertEqual(first[:2], [MOTOR, MOTOR])
        self.assertEqual(first[2:5], [TIRE, TIRE, TIRE])

    def test_gap_is_applied_to_garage_clicks(self) -> None:
        clicks = build_clicks(0, 3, 0, 0, gap=4)
        garage_idx = [i for i, (_, x, y) in enumerate(clicks) if (x, y) == MOTOR]
        deltas = [clicks[i + 1][0] - clicks[i][0] for i in garage_idx[:-1]]
        self.assertEqual(deltas, [4, 4])

    def test_model_steps_use_vehicle_selector_next_button(self) -> None:
        clicks = build_clicks(3, 1, 1, 1)
        self.assertEqual(sum(1 for _, x, y in clicks if (x, y) == (528, 368)), 3)

    def test_rejects_out_of_range_inputs(self) -> None:
        with self.assertRaises(ValueError):
            build_clicks(8, 1, 1, 1)
        with self.assertRaises(ValueError):
            build_clicks(0, 6, 1, 1)


class DecodeUpgradeCarTest(unittest.TestCase):
    def _car(self, values: dict[int, bytes]) -> bytes:
        buf = bytearray(CAR_LEN)
        for offset, raw in values.items():
            buf[offset - CAR_BASE:offset - CAR_BASE + len(raw)] = raw
        return bytes(buf)

    def test_decodes_observed_fields(self) -> None:
        raw = self._car({
            0x848: struct.pack("<d", 5.849999785423279),
            0x868: struct.pack("<f", 9.409500122070312),
            0x8B8: struct.pack("<i", 120),
            0x904: struct.pack("<i", 80),
            0x908: struct.pack("<i", 80),
            0xAA8: struct.pack("<f", 2.35111665725708),
            0xAC0: struct.pack("<i", 1),
        })
        obs = decode_upgrade_car(raw)
        self.assertEqual(obs["top_speed_848"], 5.849999785423279)
        self.assertEqual(obs["accel_868_bits"], 0x41168D50)
        self.assertEqual(obs["divisor_8b8"], 120)
        self.assertEqual(obs["max_health_904"], 80)
        self.assertEqual(obs["nominal_aa8_bits"], 0x401678B2)
        self.assertEqual(obs["armor_level_ac0"], 1)

    def test_rejects_truncated_snapshot(self) -> None:
        with self.assertRaises(ValueError):
            decode_upgrade_car(b"\0" * (CAR_LEN - 1))


def _weapon_mountability() -> dict[int, str]:
    """Per-model weapon string ('1' = mountable) from frontend_vehicle_tables.hpp."""
    header = (ROOT / "include/mcr/app/frontend_vehicle_tables.hpp").read_text(encoding="utf-8")
    block = header[header.index("frontend_vehicle_equipment{{"):]
    block = block[:block.index("}};")]
    rows = re.findall(r'\{"([01]{9})", "[01]{9}", "[01]{9}"\}', block)
    assert len(rows) == 8, len(rows)
    return dict(enumerate(rows))


class PurchaseRouteModelTest(unittest.TestCase):
    def test_default_model_keeps_the_emp_purchase_schedule(self) -> None:
        route = build_route("weapon:6", 6)
        self.assertEqual(route[-5:], [(100, 596, 456), (106, 55, 440), (112, 439, 432),
                                      (118, 55, 440), (124, 443, 449)])
        self.assertIn((88, 170, 441), route)
        self.assertIn((94, 384, 402), route)  # weapon cell 6 in the Weapons tab
        self.assertNotIn((528, 368), [(x, y) for _, x, y in route])

    def test_model_steps_come_before_buy_car(self) -> None:
        for model in (4, 6):
            route = build_route("weapon:6", 6, model)
            steps = [t for t, x, y in route if (x, y) == (528, 368)]
            self.assertEqual(len(steps), model)
            buy_car = [t for t, x, y in route if (x, y) == (439, 432)][0]
            self.assertLess(steps[-1], buy_car)
            times = [t for t, _, _ in route]
            self.assertEqual(times, sorted(times))
            self.assertEqual(len(set(times)), len(times))

    def test_plan_route_names_each_click_and_keeps_the_clicks(self) -> None:
        # Round 11: the readiness gate keys each click by the screen before it. The names must
        # not change the clicks (build_route) and each name must follow the route's own order.
        from analysis.qa_harness.fun_duel_run import ROUTE, ROUTE_SCREENS, plan_route

        self.assertEqual([(t, x, y) for t, x, y, _ in ROUTE_SCREENS], ROUTE)
        cases = [
            dict(buy="weapon:3", gap=6, buy1="special:2", model1=2),
            dict(buy="weapon:3", gap=6, buy1="none", model1=2),
            dict(buy="none", gap=6, drivers=3, buy2="defense:2", model2=0),
            dict(buy="weapon:5", gap=6, model=3, drivers=3),
        ]
        for kwargs in cases:
            plan = plan_route(**kwargs)
            self.assertEqual(build_route(**kwargs), [(t, x, y) for t, x, y, _ in plan])
            self.assertEqual(plan[0][3], "@visible")
            times = [t for t, *_ in plan]
            self.assertEqual(times, sorted(times))
        p1 = {name: t for t, _, _, name in plan_route("weapon:3", 6, buy1="special:2", model1=2)}
        self.assertEqual(p1["p1_champ"], 124)  # garage visit of participant 1 starts here
        self.assertEqual(p1["p1_champ_bought"], 148)  # Start after the Back click
        self.assertIn("p1_garage_special", p1)
        no_visit = [name for *_, name in plan_route("weapon:3", 6, buy1="none", model1=2)]
        self.assertIn("p1_champ", no_visit)
        self.assertNotIn("p1_garage_special", no_visit)
        driver2 = plan_route("none", 6, drivers=3, buy2="weapon:3")
        self.assertIn((118, 186, 402, "p2_garage_weapons"), driver2)
        self.assertEqual(driver2[-1][3], "course_selector")
        with self.assertRaises(ValueError):
            plan_route("none", 6, drivers=2, buy2="weapon:3")

    def test_weapon_six_is_mountable_only_on_models_four_five_six(self) -> None:
        # Weapon ID 6 (EMP-Missile) is cell 6 in the Weapons tab: list position 5
        # maps to ID frontend_weapon_order[5] == 6.
        self.assertEqual([4, 0, 3, 2, 8, 6, 5, 1, 7][5], 6)
        mount = _weapon_mountability()
        mountable = [m for m in range(8) if mount[m][6] == "1"]
        self.assertEqual(mountable, [4, 5, 6])


class NamedClicksTest(unittest.TestCase):
    """MCR-13 round 13: the gated schedule keeps the fixed-time timings and names each screen."""

    def test_named_schedule_has_the_fixed_timings(self) -> None:
        for args in ((0, 3, 0, 0), (2, 0, 2, 5), (7, 5, 5, 5), (0, 1, 0, 3)):
            for gap in (3, 4):
                for special in (0, 2):
                    named = build_named_clicks(*args, gap=gap, special=special)
                    self.assertEqual([c[:3] for c in named],
                                     build_clicks(*args, gap=gap, special=special))

    def test_garage_screens_are_named_by_purchased_levels(self) -> None:
        names = [c[3] for c in build_named_clicks(0, 2, 1, 0)]
        self.assertIn("p0_garage_weapons", names)  # garage entry, no purchase yet
        self.assertEqual(names[names.index("p0_garage_weapons") + 1], "p0_garage_m1t0a0")
        self.assertIn("p0_garage_m2t1a0", names)  # back to the garage after all purchases
        self.assertEqual(names[-2:], ["p0_champ_bought", "course_selector"])


if __name__ == "__main__":
    unittest.main()
