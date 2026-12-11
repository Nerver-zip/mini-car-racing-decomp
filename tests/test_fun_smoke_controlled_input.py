"""Regression for the controlled machine-gun QA input script (MCR-13 round 4).

The smoke harness held the Laser pulls (400..410 and 480..490) for a controlled machine-gun
fixture, so the native gun fired at 400 and 480 instead of the Original's 504, 528 and 552
(native 400, 424 and 448). The trigger rule is FunWeaponTrigger::update in
include/mcr/simulation/fun_weapon_trigger.hpp: the elapsed counter increments every update, and
a held trigger fires once elapsed reaches the 24-update interval, then resets it.
"""

import importlib.util
import sys
import pathlib
import unittest

SCRIPT = pathlib.Path(__file__).resolve().parents[1] / "analysis/scripts/mcr-fun-frontend-smoke.py"
MACHINE_GUN_INTERVAL = 24
MACHINE_GUN_MASK = 0x40


def load_smoke():
    # The harness imports sibling helper modules from its own directory, as when run directly.
    if str(SCRIPT.parent) not in sys.path:
        sys.path.insert(0, str(SCRIPT.parent))
    spec = importlib.util.spec_from_file_location("mcr_fun_frontend_smoke", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def parse_spans(text):
    spans = []
    for line in text.splitlines():
        if line.strip():
            start, end, mask = (int(value) for value in line.split())
            spans.append((start, end, mask))
    return spans


def machine_gun_fire_ticks(spans, first=380, last=520):
    # The elapsed counter starts far above the interval (the session has been running).
    elapsed = 1000
    fires = []
    for tick in range(first, last + 1):
        held = any(start <= tick <= end and mask & MACHINE_GUN_MASK for start, end, mask in spans)
        elapsed += 1
        if held and elapsed >= MACHINE_GUN_INTERVAL:
            fires.append(tick)
            elapsed = 0
    return fires


class ControlledInputScriptTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            cls.smoke = load_smoke()
        except ModuleNotFoundError as error:  # PIL is imported by the harness
            raise unittest.SkipTest(f"smoke harness dependency missing: {error}")

    def test_machine_gun_script_reproduces_original_cadence(self):
        text = self.smoke.controlled_input_script(400, machinegun=True)
        fires = machine_gun_fire_ticks(parse_spans(text))
        self.assertEqual(fires, [400, 424, 448])

    def test_laser_pull_script_is_unchanged(self):
        text = self.smoke.controlled_input_script(400, machinegun=False)
        self.assertEqual(text, "400 410 64\n480 490 64\n")
        self.assertEqual(machine_gun_fire_ticks(parse_spans(text)), [400, 480])

    def test_fire_check_requires_the_original_cadence(self):
        good = "".join(f"fun_qa_fire tick={t} ammo={a} projectiles=1\n"
                       for t, a in ((400, 9), (424, 8), (448, 7)))
        self.smoke.check_controlled_machinegun_fire(good)
        bad = "fun_qa_fire tick=400 ammo=9 projectiles=1\nfun_qa_fire tick=480 ammo=8 projectiles=1\n"
        with self.assertRaises(RuntimeError):
            self.smoke.check_controlled_machinegun_fire(bad)


if __name__ == "__main__":
    unittest.main()
