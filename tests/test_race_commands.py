"""Call-boundary mutations. No game, trace, display or installed emulator needed."""
from __future__ import annotations

from argparse import Namespace
from pathlib import Path
import struct
import tempfile
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from analysis.qa_harness import race_commands as rc, fun_capture as fc
from analysis.qa_harness.versus_setup import compare_setup
from analysis.qa_harness.versus_replay import independent_plan
from analysis.qa_harness.cpu_comparison import compare_objects, native_objects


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
    def test_results_require_every_finish_and_telemetry_sample(self):
        from analysis.qa_harness.capture_mcr14_results import verify_runout
        telemetry = bytearray(3482 * 512)
        finish = bytearray()
        for tick in range(3482):
            struct.pack_into("<IHHI", telemetry, tick * 512, 0x3141514D, 2, 0, tick)
            if tick >= 499:
                count = 0 if tick <= 2882 else 1 if tick <= 2935 else 2
                finish.extend(struct.pack("<7I", tick, count, min(600, 3482 - tick), 0, 0, 0, 1))
        verify_runout(finish, telemetry)
        with self.assertRaises(ValueError):
            verify_runout(finish[:-28], telemetry)
        with self.assertRaises(ValueError):
            verify_runout(finish, telemetry[:-512])
        finish[(2936 - 499) * 28 + 4] = 1
        with self.assertRaises(ValueError):
            verify_runout(finish, telemetry)

    def test_effect_capture_flags_are_required_and_exclusive(self):
        from analysis.qa_harness.capture_mcr14_difficulty import verify_effect_telemetry
        base = bytes(3 * 512)
        frame = bytearray(base)
        frame[512 + 6] = 8
        verify_effect_telemetry(base, frame, [1])
        for offset in (6, 518, 519, 1030):
            invalid = frame.copy()
            invalid[offset] ^= 8
            with self.assertRaises(ValueError):
                verify_effect_telemetry(base, invalid, [1])

    def test_gear_object_identity_and_completeness(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "qa-io").mkdir()
            path = root / "qa-io/fun_rear_objects.bin"
            empty = struct.pack("<16xi12x", -1)
            mine = struct.pack("<fffh2xiB11x", 1., 2., .25, 0, 100, 1)
            path.write_bytes(bytes(16) + empty + mine + empty * 598)
            def compare(lines):
                return compare_objects(root, native_objects(lines, 0), 0)["status"]
            header = "G,0,1"
            row = "W,0,1,1,2,0.25,0,100,1"
            self.assertEqual(compare([header, row]), "PASS")
            self.assertEqual(compare([header, row[:-1] + "0"]), "DIVERGED")
            self.assertEqual(compare([header, row.replace("W,0,1", "W,0,2")]), "DIVERGED")
            self.assertEqual(compare(["G,0,0"]), "DIVERGED")
            for lines in ([header], [header, row, row], ["G,1,1", row]):
                with self.assertRaises(ValueError):
                    compare(lines)
            path.write_bytes(path.read_bytes()[:-1])
            with self.assertRaises(ValueError):
                compare([header, row])

    def test_independent_capture_marker(self):
        first = {"seed": 10000}
        second = dict(first, independent_repeat=True)
        self.assertTrue(independent_plan("course4", first, second))
        self.assertFalse(independent_plan("medium", first, second))
        self.assertTrue(independent_plan("medium", dict(first, independent_repeat=False), second))
        self.assertFalse(independent_plan("course4", first, dict(second, seed=1)))
        self.assertFalse(independent_plan("course4", first, dict(second, independent_repeat=1)))
        self.assertFalse(independent_plan("course4", second, second))

    def test_setup_draws_are_site_and_order_sensitive(self):
        data = fc.DRAW.pack(0, 0, 0, 0, 0x4191a7, 0, 0, 2142661011, 10000)
        rows = []
        state = 2142661011
        for i, site in enumerate((0x419254, 0x41b867, 0x421b78), 1):
            before = state
            state = (state*214013 + 2531011) & 0xffffffff
            value = (state >> 16) & 0x7fff
            data += fc.DRAW.pack(i, 0, 0, 1, site, before, i-1, state, value)
            rows.append(f"I,{site},{before},{value},{state}")
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "qa-io").mkdir()
            path = root / "qa-io/fun_oracle_rng.bin"
            path.write_bytes(data)
            self.assertEqual(compare_setup(root, rows)["status"], "PASS")
            for wrong in (rows[:-1], rows + rows[:1], rows[::-1], [rows[0], rows[0], rows[2]],
                          [rows[0].replace(str(0x419254), str(0x419255)), *rows[1:]]):
                self.assertEqual(compare_setup(root, wrong)["status"], "DIVERGED")
            path.write_bytes(data[:-1])
            with self.assertRaises(ValueError):
                compare_setup(root, rows)

    def test_cpu1_requires_both_phases_and_current_route(self):
        frames, rows = fixture()
        def active(car):
            result = bytearray(car)
            result[0x795-rc.CAR_START] = 1
            return bytes(result)

        for frame in frames:
            frame.cars = tuple(map(active, frame.cars))
        for row in rows:
            row[-1] = active(row[-1])
        state = bytearray(572)
        struct.pack_into("<3Ii", state, 0x154, 0x1000, 0, 3, -1)
        snapshots = []
        for row in rows:
            if row[8] == rc.DECIDE:
                snapshots.append([b"CPU1", row[0], row[9], row[2], row[1], bytes(state)])

        def load():
            return rc.decode(b"".join(rc.ROW.pack(*r) for r in rows), 4, frames, [(0, 0, 0)]*5,
                             controller=b"".join(rc.CONTROLLER.pack(*s) for s in snapshots))

        self.assertEqual([d.segment for d in load()], [-1]*6)
        for offset, why in [(0x114, "setup"), (0x164, "command"), (0x160, "segment")]:
            changed = state.copy()
            changed[offset] ^= 1
            snapshots[1][-1] = changed
            with self.assertRaisesRegex(ValueError, why):
                load()
            snapshots[1][-1] = bytes(state)
        for index, offset, why in ((1, 0x21c, "controller write"),
                                   (2, 0x17c, "between-call write")):
            changed = state.copy()
            changed[offset] ^= 1
            snapshots[index][-1] = changed
            with self.assertRaisesRegex(ValueError, why):
                load()
            snapshots[index][-1] = bytes(state)
        changed = bytearray(rows[0][-1])
        changed[0x91c - rc.CAR_START] ^= 1
        rows[0][-1] = changed
        with self.assertRaisesRegex(ValueError, "stale observation"):
            load()
        rows[0][-1] = frames[0].cars[1]
        contact = bytearray(rows[-4][-1])
        contact[0xa39 - rc.CAR_START] = 1
        rows[-4][-1] = contact
        frames[5].cars = (frames[5].cars[0], contact)
        with self.assertRaisesRegex(ValueError, "decision write"):
            load()  # A disabled controller cannot consume the latch.
        state[0x141] = state[0x178] = 1
        for snapshot in snapshots:
            snapshot[-1] = bytes(state)
        self.assertTrue(load()[-1].command.clear_contact)
        snapshots[0], snapshots[1] = snapshots[1], snapshots[0]
        with self.assertRaisesRegex(ValueError, "order"):
            load()
        snapshots.pop()
        with self.assertRaisesRegex(ValueError, "incomplete CPU1"):
            load()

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
