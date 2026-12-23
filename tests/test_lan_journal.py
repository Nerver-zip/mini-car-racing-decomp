"""Test the native paired trace gate with no display, process or assets."""
import tempfile
import sys
from pathlib import Path
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from analysis.qa_harness import lan_arena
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


def analog_script(peer):
    """MCRJ2 (LAN protocol 3): three integers per row, analog values."""
    host = (5, -307, 410)       # flags, steering, throttle
    guest = (0, 1024, -1024)
    empty = (0, 0, 0)
    local = [*host, *empty] if peer == 1 else [*empty, *guest]
    text = script(peer).replace("MCRJ1 ", "MCRJ2 ")
    rows = []
    for line in text.splitlines():
        f = line.split()
        if f[0] == "I":
            line = " ".join([*f[:3], *map(str, local), *["0"]*18])
        elif f[0] == "W":
            line = " ".join([*f[:5], *map(str, (*host, *guest)), *["0"]*18])
        rows.append(line)
    return "\n".join(rows) + "\n"


class AnalogJournalTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.paths = [Path(self.temp.name, f"{n}.txt") for n in (1, 2)]

    def tearDown(self):
        self.temp.cleanup()

    def test_masks_map_to_protocol_3_endpoints(self):
        # lan::command_from_mask: forward 1, reverse 2, left 4, right 8, actions above.
        self.assertEqual(native.from_mask(0), (0, 0, 0))
        self.assertEqual(native.from_mask(1 | 8 | 16), (1, 1024, 1024))
        self.assertEqual(native.from_mask(2 | 4 | 256), (16, -1024, -1024))
        self.assertEqual(native.from_mask(1 | 2 | 4 | 8), (0, 0, 0))
        self.assertEqual(native.from_mask(native.RETAIN_MASK), (0x80, 0, 0))
        self.assertTrue(all(native.valid_command(native.from_mask(m)) for m in range(512)))

    def test_window_line_rows(self):
        rows = [(1, -512, 1024)] + [(0, 0, 0)] * 6 + [(0x80, 0, 0)]
        line = b"W 8 1234 0 0 " + b" ".join(b"%d %d %d" % r for r in rows) + b"\n"
        self.assertEqual(native.window_commands(line), rows)
        with self.assertRaises(ValueError):
            native.window_commands(b"W 8 1234 0 0 1 2 3\n")

    def test_pair_with_analog_commands(self):
        for peer, path in enumerate(self.paths, 1):
            path.write_text(analog_script(peer))
        result, = native.verify(self.paths, 1, timed="normal")
        self.assertEqual(result["ticks"], 6)
        journal, = native.rounds(self.paths[0])
        self.assertEqual(journal.windows[0][3:5], ((5, -307, 410), (0, 1024, -1024)))
        self.assertFalse(native.retained(journal.windows[0][3]))
        self.assertTrue(native.retained((0x80, 0, 0)) and native.retained(native.RETAIN_MASK))

    def test_reject_crossed_or_invalid_analog_input(self):
        for before, after in (("5 -307 410 0 1024 -1024", "5 -307 411 0 1024 -1024"),
                              ("5 -307 410 0 0 0", "5 -1025 410 0 0 0"),
                              ("5 -307 410 0 0 0", "133 -307 410 0 0 0"),
                              ("5 -307 410 0 0 0", "5 -307 410 0 1 0")):
            for peer, path in enumerate(self.paths, 1):
                path.write_text(analog_script(peer))
            self.assertIn(before, analog_script(1))
            self.paths[0].write_text(analog_script(1).replace(before, after, 1))
            with self.assertRaises(ValueError):
                native.verify(self.paths, 1)


def filled_script(peer, filled, command):
    """MCRJ3 (LAN protocol 4): the guest's row in window 4 was filled in."""
    lines = []
    for line in analog_script(peer).replace("MCRJ2 ", "MCRJ3 ").splitlines():
        f = line.split()
        if f[0] == "W":
            late = f[1] == "4"
            line = " ".join([*f[:5], str(filled if late else 0), *f[5:8],
                             *(map(str, command) if late else f[8:11]), *f[11:]])
        lines.append(line)
    return "\n".join(lines) + "\n"


class SubstitutedJournalTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.paths = [Path(temp.name, f"{n}.txt") for n in (1, 2)]

    def write(self, filled, command):
        for peer, path in enumerate(self.paths, 1):
            path.write_text(filled_script(peer, filled, command))

    def test_filled_window(self):
        self.write(2, (0, 1000, 0))
        result, = native.verify(self.paths, 1)
        self.assertEqual([p["filled_windows"] for p in result["peers"]], [1, 1])

    def test_own_command_changes_only_when_filled(self):
        self.write(0, (0, 1000, 0))
        with self.assertRaisesRegex(ValueError, "crossed input"):
            native.verify(self.paths, 1)

    def test_late_shot_joins_the_next_command(self):
        self.write(0, (4, 1024, -1024))
        native.verify(self.paths, 1)

    def test_missing_offer_needs_a_filled_row(self):
        for filled in (2, 0):
            self.write(filled, (0, 1024, -1024))
            text = self.paths[1].read_text()
            offer = next(x for x in text.splitlines() if x.startswith("I 4 "))
            self.paths[1].write_text(text.replace(offer + "\n", ""))
            if filled:
                native.verify(self.paths, 1)
            else:
                with self.assertRaisesRegex(ValueError, "unoffered"):
                    native.verify(self.paths, 1)

    def test_first_difference(self):
        self.write(2, (0, 1000, 0))
        self.assertIsNone(native.first_difference(*self.paths))
        text = self.paths[1].read_text()
        # A race that broke off agrees as far as it goes.
        self.paths[1].write_text(text[:text.index("G 4 ")] + "G 4")
        self.assertIsNone(native.first_difference(*self.paths))
        self.paths[1].write_text(text.replace("T 3 42 1 ", "T 3 41 9 "))
        report = native.first_difference(*self.paths)
        self.assertIn("race 1, record T 3, 3 equal ticks before", report)
        self.assertIn("state 42 != 41, cars 1 != 9", report)


class FaultReportTest(unittest.TestCase):
    def test_sections_and_limits(self):
        from analysis.qa_harness import lan_faults
        rows = [[], []]
        for ms in range(0, 8000, 10):
            tick = 400 + ms*120//1000
            for peer in range(2):
                # Peer 1 stops for a second. Peer 2 guesses meanwhile.
                if peer == 0 and 2000 < ms < 3000:
                    continue
                known = 400 + 240 if peer and 2000 < ms < 3000 else tick
                rows[peer].append(f"F {ms*1000} {tick} {known} {known+4}")
        rows[0].insert(201, "Q 2000000 5")
        with tempfile.TemporaryDirectory() as folder:
            paths = [Path(folder, str(n)) for n in (1, 2)]
            for path, lines in zip(paths, rows):
                path.write_text("\n".join(lines) + "\n")
            quiet, freeze = lan_faults.report(paths, ["freeze@640:1000", ""])
        self.assertEqual((quiet["fault"], freeze["fault"], freeze["owner"]), ("none", "freeze", 1))
        self.assertGreaterEqual(freeze["peers"][0]["still_ms"], 990)
        self.assertLess(freeze["peers"][1]["still_ms"], 30)
        self.assertGreater(freeze["peers"][1]["guess_ticks"], 100)
        self.assertEqual(lan_faults.judge([quiet, freeze]), [])
        freeze["peers"][1]["still_ms"] = 900
        self.assertEqual(len(lan_faults.judge([quiet, freeze])), 1)


class JournalTest(unittest.TestCase):
    def test_championship_ledger_order(self):
        j = native.Journal((1, 1, 123, 0, 0, 4), count=8)
        with self.assertRaises(ValueError):
            j.append("Z", (0,)*11)
        for i in range(8):
            j.append("Y", (i,)+(0,)*28)
        with self.assertRaises(ValueError):
            j.append("Y", (1,)+(0,)*28)
        j.frames = 4
        for i in range(7):
            j.append("Z", (i,)+(0,)*10)
        j.awards = [(i,)+(0,)*8 for i in range(8)]
        with self.assertRaisesRegex(ValueError, "missing Championship"):
            j.append("L", (1, 0, 2, 0, 0))

    def test_per_peer_campaign_keys(self):
        from types import SimpleNamespace
        from analysis.qa_harness.lan_campaign import commands
        race = SimpleNamespace(owners=[(0, 0), (1, 1)], end=17,
                               streams=[[(4, 8, 5), (8, 12, 1)], [(0, 4, 9), (12, 18, 2)]])
        self.assertEqual(commands([race], [1, 1]),
                         ["1 0 0 0\n1 4 0 5\n1 8 0 1\n1 12 0 0\n",
                          "1 0 0 9\n1 4 0 0\n1 12 0 2\n"])
        compacted = SimpleNamespace(owners=[(1, 1), (2, 2)], end=17, streams=race.streams)
        self.assertEqual(commands([compacted], [2, 1]),
                         ["1 0 1 0\n1 4 1 5\n1 8 1 1\n1 12 1 0\n",
                          "1 0 0 9\n1 4 0 0\n1 12 0 2\n"])
        with self.assertRaisesRegex(RuntimeError, "owner out of range"):
            commands([compacted], [1, 1])
        for span in ((3, 8, 1), (4, 16, 1), (12, 14, 1), (12, 16, 16)):
            race.streams[0][-1] = span
            with self.assertRaises((ValueError, RuntimeError)):
                commands([race], [1, 1])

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
        result = dict(round=1, mode=1, cpus=[1], final=[car, car | dict(place=1, money=0)],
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

    def test_arena_per_tick_objectives(self):
        def arena(peer):
            lines = []
            for line in script(peer).replace("882 0 1 3456", "882 0 4 3456").splitlines():
                lines.append(line)
                if line.startswith("G "):
                    tick = int(line.split()[1])
                    lines.append(f"U {tick} 8 0 10 1 221 0 0 0 0")
            return "\n".join(lines)+"\n"
        for i, path in enumerate(self.paths, 1):
            path.write_text(arena(i))
        race, = native.verify(self.paths, 1)
        self.assertEqual(race["objectives"], [(-1, 1)])
        journal, = native.rounds(self.paths[0])
        source = [dict(round=1, tick=max(0, t), remaining=0, duration=0,
                       limit=10, variant=2, owner=1, keep_counter=221, flag_x=0, flag_y=0, flag_z=0) for t in range(-1, 6)]
        self.assertFalse(cross.objective_frames(journal, source)["mismatches"])
        source[2]["flag_x"] = 0x3f800000
        report = cross.objective_frames(journal, source)
        self.assertEqual(report["max_abs"]["flag_x"], 1)
        self.assertEqual(report["first"]["field"], "flag_x")
        source[2]["flag_x"] = 0
        source[4]["owner"] = 0
        report = cross.objective_frames(journal, source)
        self.assertEqual((report["first"]["field"], report["first"]["tick"]), ("owner", 3))
        for fault in ("", "U 1 8 0 10 2 221 0 0 0 0\n", "U 1 8 0 10 1 221 1 1 1 1\n"):
            self.paths[1].write_text(arena(2).replace("U 1 8 0 10 1 221 0 0 0 0\n", fault))
            with self.assertRaises(ValueError):
                native.verify(self.paths, 1)

        for tick in (-1, 3):
            for i, path in enumerate(self.paths, 1):
                path.write_text(arena(i).replace(f"U {tick} 8 0 10 1", f"U {tick} 8 0 10 2"))
            with self.assertRaisesRegex(ValueError, "carrier"):
                native.verify(self.paths, 1)

    def test_arena_award_clock_and_owner(self):
        def fixture(winner=1, first_lock=1, duration=600):
            j = native.Journal((1, 1, 0, 0, 3, 0, 0, 255, 255, 255), count=2)
            j.stamps = list(range(duration))
            for tick in range(-1, duration):
                owner = 1 if tick < 0 else 255
                j.shared.append(("G", tick, 0, 600-max(0, tick), 0, 0, 0, 0))
                j.shared.append(("U", tick, 8, 0, 1, owner, 1, int(owner == 255), 0, 0, 0))
                for row in range(2):
                    car = dict.fromkeys(CAR, 0)
                    car["score"] = int(row == winner and tick >= 0)
                    car["finish_lock"] = int(tick >= first_lock)
                    car["rank"] = row if tick < 1 else 1-row
                    car["place"] = 0xffffffff if tick < 1 else (row if tick == 1 else 1-row)
                    j.shared.append(("C", tick, row, *car.values()))
                if tick >= 0:
                    j.shared.append(("T", tick))
            return j

        good = lan_arena.first_match(fixture(), False)
        self.assertEqual(good, {"score_changes": [(0, 1, 1)], "expiry": 0})
        for options, why in ((dict(winner=0), "non-carrier"), (dict(first_lock=2), "lock"),
                             (dict(duration=599), "runout")):
            with self.assertRaisesRegex(RuntimeError, why):
                lan_arena.first_match(fixture(**options), False)

    def test_masks(self):
        car = dict(buttons=19, throttle=0x3f800000, steer=0xbf800000)
        self.assertEqual(cross.mask(car), 19*16+5)
        with self.assertRaises(ValueError):
            cross.mask(dict(car, throttle=1))


if __name__ == "__main__":
    unittest.main()
