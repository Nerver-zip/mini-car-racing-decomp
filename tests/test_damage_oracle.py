"""Asset-free contract and credit-boundary checks for E3."""
from __future__ import annotations

import os
from pathlib import Path
import subprocess
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from analysis.qa_harness import damage_oracle as oracle


class DamageOracleTest(unittest.TestCase):
    def test_reject_unverified_code_before_importing_emulator(self):
        with self.assertRaisesRegex(ValueError, "hash"):
            list(oracle.original(bytes(512)))

    def test_trial_identity_and_shape(self):
        rows = [f"{c.delay} {c.amount} {c.initial} {c.protection} {int(c.hazard)}" + " 0"*12
                for c in oracle.CASES]
        self.assertEqual(len(set(rows)), 60)
        self.assertEqual(len(list(oracle.native_rows("\n".join(rows)))), 60)
        for bad in (rows[:-1], rows + rows[-1:], rows[1:]+rows[:1], [*rows[:-1], rows[-1]+" 1"]):
            with self.assertRaises(ValueError):
                list(oracle.native_rows("\n".join(bad)))

    def test_native_credit_and_hazard(self):
        binary = Path(os.environ.get("MCR_QA_DAMAGE", ROOT/"build/core/mcr_damage_oracle"))
        if not binary.is_file() and "MCR_QA_DAMAGE" not in os.environ:
            self.skipTest("build mcr_damage_oracle for native branch controls")
        stream = "39 16 16 0 0\n40 16 16 0 0\n41 16 16 0 0\n1 20 20 1 1\n"
        run = subprocess.run([binary], input=stream, text=True, capture_output=True, check=True)
        self.assertEqual([list(map(int, line.split()[5:])) for line in run.stdout.splitlines()], [
            [1, -1, 1, 40, 0, 0, 0, 1, 1, 1, 0, 1],
            [0, -1, 0, 40, 0, 1, 0, 1, 0, 0, 1, 0],
            [-1, -1, 0, 40, 0, 1, 0, 1, 0, 0, 1, 0],
            [39, 19, 1, 39, 0, 0, 24, 0, 1, 0, 0, 0],
        ])
        for bad in ("40 20", "42 20 20 1 0", "40 20 20 0 2", "junk"):
            self.assertNotEqual(subprocess.run([binary], input=bad, text=True, capture_output=True).returncode, 0)


if __name__ == "__main__":
    unittest.main()
