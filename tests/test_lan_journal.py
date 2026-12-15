"""Test the native paired trace gate with no display, process or assets."""
import tempfile
import sys
from pathlib import Path
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from analysis.qa_harness import lan_differential as cross
from analysis.qa_harness import lan_journal as native
from analysis.qa_harness.lan_ticks import CAR


def script(peer):
    role = peer-1
    local = [5, 0] if role == 0 else [0, 9]
    records = [("MCRJ1", 1, peer, 882, 0, 1, 3456, role, 255, 255, 255),
               ("R", (882*214013+2531011) & 0xffffffff)]
    for tick in range(-1, 6):
        if tick >= 0 and tick % 4 == 0:
            records += [("I", tick, tick*8000, *local, *[0]*6),
                        ("W", tick, tick*8000+1, 1, 0, 5, 9, *[0]*6)]
        records += [("G", tick, -1, max(0, 5-tick), 1, 0, 0, 0)]
        for i in range(2):
            car = dict.fromkeys(CAR, 0)
            car["place"] = i if tick >= 0 else -1
            car["resource"] = 266+14*i
            records.append(("C", tick, i, *car.values()))
        if tick >= 0:
            records.append(("T", tick, 14*tick, 1, 2, 3, 4, 5, tick*8333+20))
    records += [("F", 6, 3, 60000), ("A", 0, 0, 0, 0, 0, 5, 5, 5, 5),
                ("A", 1, 1, 0, 0, 0, 2, 2, 2, 2), ("L", 1, 8, 1234, 1, 2)]
    return "".join(" ".join(map(str, row))+"\n" for row in records)


class JournalTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.paths = [Path(temp.name) / f"peer{peer}" for peer in (1, 2)]
        for peer, path in enumerate(self.paths, 1):
            path.write_text(script(peer))

    def test_pair(self):
        result, = native.verify(self.paths, 1, timed="normal")
        self.assertEqual(result["ticks"], 6)
        journal, = native.rounds(self.paths[0])
        init, zero, one, *rest = cross.circuit_frames(journal)
        self.assertEqual(init["tick"], 0)
        self.assertEqual(zero["cars"][0]["place"], 0xffffffff)
        self.assertEqual(one["cars"][1]["place"], 1)
        self.assertEqual(one["draws"], 0)

    def test_pause_barrier(self):
        for peer, path in enumerate(self.paths, 1):
            path.write_text(script(peer).replace("I 4 ", "P 4 50000\nI 4 "))
        native.verify(self.paths, 1)
        self.paths[1].write_text(script(2))
        with self.assertRaisesRegex(ValueError, "different pause ticks"):
            native.verify(self.paths, 1)
        self.paths[1].write_text(script(2).replace("G 3 ", "P 3 40000\nG 3 "))
        with self.assertRaisesRegex(ValueError, "pause outside command boundary"):
            native.verify(self.paths, 1)

    def test_truncated_or_duplicate_ledger(self):
        for suffix in ("L 1 8 1234 1 2\n", "T 6", "", None):
            raw = script(2)
            if suffix is None:
                raw = raw.replace("A 1 1", "A 0 1")
            elif not suffix:
                raw = raw[:raw.rindex("L ")]
            else:
                raw += suffix
            self.paths[1].write_text(raw)
            with self.assertRaises(ValueError):
                native.verify(self.paths, 1)

    def test_reject_changed_state_input_or_owner(self):
        for before, after in (("I 0 0 0 9", "I 0 0 5 9"),
                              ("W 0 1 1 0 5 9", "W 0 1 1 0 5 5"),
                              ("T 3 42", "T 3 41"), ("T 3 42", "T 4 42"),
                              ("L 1 8 1234", "L 1 8 1235"),
                              ("MCRJ1 1 2", "MCRJ1 1 1")):
            self.assertIn(before, script(2))
            self.paths[1].write_text(script(2).replace(before, after))
            with self.assertRaises(ValueError):
                native.verify(self.paths, 1)

    def test_rematch_uses_slot_origin_and_place(self):
        # Heading zero. Different-sized models change centers on swap.
        journal = native.Journal((), slots=(0, 1), extents=[1., 2.], count=2)
        def centers(x, y):
            import struct
            def bits(v):
                return struct.unpack("<Q", struct.pack("<d", v))[0]
            journal.origins = [(bits(v), 0, bits(1.), 0) for v in (x, y)]
            return journal.grid()
        first = dict(awards=[(1,), (0,)], course=0, slots=(0, 1), grid=centers(4, 9))
        second = dict(course=0, slots=(1, 0), grid=centers(10, 3))
        native.check_rematch(first, second)
        for wrong in (dict(slots=(0, 1)), dict(grid=centers(9, 4)), dict(grid=[])):
            with self.assertRaises(ValueError):
                native.check_rematch(first, second | wrong)
        native.check_rematch(first, second | dict(course=1, grid=centers(20, 31)))

    def test_reject_missed_live_bound(self):
        self.paths[1].write_text(script(2).replace("W 0 1 1", "W 0 900000 900000"))
        with self.assertRaises(ValueError):
            native.verify(self.paths, 1, timed="degraded")

    def test_recompute_versus_balance_and_points(self):
        car = dict.fromkeys(CAR, 0)
        car.update(active=1, laps=1, money=2)
        result = dict(round=1, cpus=[1], final=[car, car | dict(place=1, money=0)],
                      awards=[(0, 3, 0, 0, 200, 1600, 1800, 1000, 1000),
                              (1, 1, 0, 0, 0, 1400, 1400, 600, 600)])
        menus = [[[1, 1, 0, 3, 1, 0, 47000, 1000, 0]]]
        native.check_versus([result], menus, natural=True)
        for key, value in (("money", 1), ("laps", 0), ("place", 1), ("victim1", 1)):
            with self.assertRaises(ValueError):
                native.check_versus([result | dict(final=[car | {key: value}, car])],
                                    menus, natural=True)
        menus[0][0][6] += 1
        with self.assertRaises(ValueError):
            native.check_versus([result], menus, natural=True)

    def test_masks(self):
        car = dict(buttons=19, throttle=0x3f800000, steer=0xbf800000)
        self.assertEqual(cross.mask(car), 19*16+5)
        with self.assertRaises(ValueError):
            cross.mask(dict(car, throttle=1))


if __name__ == "__main__":
    unittest.main()
