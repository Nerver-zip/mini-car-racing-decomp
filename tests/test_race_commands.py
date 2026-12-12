"""Call-boundary mutations. No game, trace, display or installed emulator needed."""
from __future__ import annotations

from argparse import Namespace
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from analysis.qa_harness import race_commands as rc


def fixture():
    blank = bytes(rc.CAR_SIZE)
    ack = bytearray(blank)
    ack[rc.CLEAR] = 1
    frames = [Namespace(cars=(blank, blank), draws=0) for _ in range(7)]
    frames[5].cars = (blank, ack)
    rows = []
    for t in range(-1, 5):
        phase = 1 if t == -1 else 2
        fresh = t in (-1, 0, 4)
        site = rc.REFRESH if fresh else rc.HOLD
        def push(caller, after, state=blank):
            driver = int(caller != rc.HUMAN)
            rows.append([len(rows), phase if driver else 3, max(t, 0), max(t, 0),
                         2, 1, driver, driver+1, caller, after, 0, 0, 0,
                         int(caller == rc.DECIDE and fresh), 0, state])
        if t == 0:
            push(rc.HUMAN, 0)
            push(rc.HUMAN, 1)
        push(rc.DECIDE, 0, ack if t == 4 else blank)
        push(site, 0)
        push(site, 1)
        push(rc.DECIDE, 1)
    return frames, rows


def check(frames, rows):
    return rc.decode(b"".join(rc.ROW.pack(*row) for row in rows), 4, frames, [(0, 0, 0)]*5)


class CommandsTest(unittest.TestCase):
    def test_distinct_initialization_and_first_update(self):
        frames, rows = fixture()
        result = check(frames, rows)
        self.assertEqual([d.tick for d in result if d.refresh], [-1, 0, 4])
        self.assertEqual([d.tick for d in result if d.command.clear_ack], [4])

    def test_order_and_side_effects(self):
        for i, j, value, why in [
                (4, 8, rc.HOLD, "command order"), (10, 13, 1, "command order"),
                (10, 12, 2, "held command"), (6, 14, 2, "RNG interval"),
                (7, 15, b"x"+bytes(rc.CAR_SIZE-1), "latch write"),
                (6, 15, b"x"+bytes(rc.CAR_SIZE-1), "decision write")]:
            with self.subTest(index=i, word=j):
                frames, rows = fixture()
                rows[i][j] = value
                with self.assertRaisesRegex(ValueError, why):
                    check(frames, rows)
        frames, rows = fixture()
        with self.assertRaisesRegex(ValueError, "incomplete"):
            check(frames, rows[:-1])
        rows[0], rows[1] = rows[1], rows[0]
        with self.assertRaisesRegex(ValueError, "order"):
            check(frames, rows)

    def test_missing_acknowledgement_and_signed_zero_are_visible(self):
        frames, rows = fixture()
        for row in rows[-3:]:
            row[-1] = rows[-4][-1]
        with self.assertRaisesRegex(ValueError, "decision write"):
            check(frames, rows)
        frames, rows = fixture()
        rows[10][10] = 0x80000000
        with self.assertRaisesRegex(ValueError, "held command"):
            check(frames, rows)

    def test_reference_must_precede_decision(self):
        frames, rows = fixture()
        before = bytearray(rc.CAR_SIZE)
        struct.pack_into("<i", before, 0xad4 - rc.CAR_START, 1)
        frames[2].cars = (bytes(rc.CAR_SIZE), before)
        with self.assertRaisesRegex(ValueError, "stale observation"):
            check(frames, rows)


if __name__ == "__main__":
    unittest.main()
