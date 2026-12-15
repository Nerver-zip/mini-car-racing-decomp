"""Independent controls for race ledgers, promotions and desktop replays."""
from pathlib import Path
from hashlib import sha256
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

try:
    import numpy as np
except ImportError:
    np = None

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from analysis.qa_harness import championship_ledger as ledger, circuit_records as records
from analysis.qa_harness import championship_league as league, championship_frames as frames
from analysis.qa_harness import championship_moon as moon
from analysis.qa_harness import championship_season as season
from analysis.qa_harness import championship_capture as launch
from analysis.qa_harness.window_trace import verify_handoffs


def owner(race):
    raw = bytearray(records.OWNER_SIZE)
    struct.pack_into("<10i", raw, 0, 5, 0, 0, 11500, 4, 0, 2, 6, 0, race)
    struct.pack_into("<8i", raw, 0x337c-0x3034, *range(8))
    for i in range(8):
        ptr = 0x33a0-0x3034 + 0x6c*i
        struct.pack_into("<i", raw, ptr+8, i-2 if i >= 2 else -1)
        struct.pack_into("<ii", raw, ptr+0x4c, 1000+i, 0)
    return raw


class LedgerTest(unittest.TestCase):
    def test_ledger_panels_use_the_previous_pointer_and_original_click_number(self):
        actions = [["menu", 0, 3000, 55, 440],
                   ["circuit_settlement.bin", 5268, 3000, 320, 389],
                   ["circuit_rating.bin", 44, 3000, 320, 388],
                   ["menu", 0, 3500, 55, 440]]
        for seats in range(1, 5):
            schedule = frames.ledger_panel_schedule(actions + actions[-1:] * (seats-1), seats)
            self.assertEqual(schedule, [
                (2, ("results", (55, 440))), (3, ("rating", (320, 389))),
                (4, ("menu", (320, 388)))])
        for invalid in (actions[1:], actions[:-1], actions[:2] + actions[3:],
                        actions + [actions[-1]], actions[::-1]):
            with self.assertRaisesRegex(ValueError, "unexpected ledger panels"):
                frames.ledger_panel_schedule(invalid, 1)

    def test_panel_check_rejects_reused_recordings_and_changed_desktop_input(self):
        inputs = dict(profile_sha256="profile", first_end=10005, second_end=480)
        plan = dict(inputs, schema=ledger.SCHEMA)
        report = dict(inputs, seats=1, runs=["a", "b"], case="championship-ledger-0-easy",
                      input_sha256="input")
        first = ({"evidence_dir": "a"}, plan)
        second = ({"evidence_dir": "b"}, plan)
        for repeat, sha in ((first, "input"), (second, "different"),
                            ((second[0], dict(plan, first_end=10410)), "input")):
            with patch.object(frames.local.capture, "observation_metadata", side_effect=[first, repeat]), \
                    patch.object(frames, "digest", return_value=sha), \
                    self.assertRaisesRegex(ValueError, "unmatched ledger panel inputs"):
                frames.compare_panels(Path("desktop"), report, preview=None, dat=None)

    def test_repeats_must_use_the_same_observer(self):
        second = self.root / "repeat"
        second.mkdir()
        (self.root / "plan.json").write_text('{"shim_sha256": "first"}')
        (second / "plan.json").write_text('{"shim_sha256": "second"}')
        with self.assertRaisesRegex(ValueError, "plan or shim"):
            ledger.verify_repeat(self.root, second, {"run": "a"}, {"run": "b"}, None)

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        raw = bytearray()
        for race, phase in ((1, 2), (1, 0), (1, 1), (2, 2)):
            raw += records.SNAPSHOT.pack(0x31534c43, race, phase, records.OWNER_SIZE, owner(race-1))
        (self.root / "circuit_settlement.bin").write_bytes(raw)
        self.order = list(range(8))
        self.write_rating(self.order)
        self.accounts = records.snapshots(self.root, 5, 2)
        self.data = bytearray(records.STRIDE)
        self.tables = dict(A=[(i, *([0]*8)) for i in range(8)],
                           B=[(n, i, *fields) for n, k in enumerate((0, 2, 3))
                              for i, fields in enumerate(records.accounts(self.accounts[k]))])
        self.groups = dict(R=[(i, *([0]*6)) for i in range(8)], P=[(i, 0) for i in range(8)],
                           G=[(1000, 0, 1, 1), (1001, 0, 1, 1)])
        self.accounts[2] = bytearray(self.accounts[2])
        struct.pack_into("<8i", self.accounts[2], 0x335c-0x3034, *self.order)

    def write_rating(self, order):
        (self.root / "circuit_rating.bin").write_bytes(
            records.RATING.pack(1, *([0]*8), *order))

    def settlement(self):
        records.compare_settlement(self.root, self.tables, self.groups,
                                   self.accounts, self.data, 0, 2)

    def test_identity_even_when_awards_tie(self):
        self.settlement()
        self.write_rating([1, 0, *range(2, 8)])
        with self.assertRaisesRegex(ValueError, "Overall Rating row 0"):
            self.settlement()

    def test_qualification_rejects_swapped_drivers_with_the_same_count(self):
        flags = [1, 0, *([0] * 6)]
        rating = records.RATING.pack(1, *flags, *self.order)
        def verify(markers):
            return records.compare_panels(self.accounts[2], self.tables["A"], self.groups,
                                          self.data, 0, records.RATING.unpack(markers), 1, flags)
        verify(rating)
        swapped = records.RATING.pack(1, 0, 1, *([0] * 6), *self.order)
        with self.assertRaisesRegex(ValueError, "unexpected rating markers"):
            verify(swapped)

    def test_tenth_settlement_is_checked_before_replacing_the_roster(self):
        race = league.Race(0, 0, [], [(0, 0), (1, 1)], self.groups, [0]*8)
        tables = dict(A=self.tables["A"]*10, B=self.tables["B"][:16]*10)
        (self.root / "circuit_rating.bin").write_bytes(b"".join(
            records.RATING.pack(i, *race.flags, *self.order) for i in range(1, 11)))

        def check():
            league.verify_accounts(self.root, [race]*10, self.accounts[:3]*10, tables, self.data*10)

        check()
        phase, row, credits, *rest = tables["B"][-1]
        tables["B"][-1] = (phase, row, credits+1, *rest)
        with self.assertRaisesRegex(ValueError, "race 10 awards row 7"):
            check()

    def test_moon_flight_and_recovery_use_contact_transitions(self):
        path, native = self.root / "contacts.bin", self.root / "trace.csv"
        data = bytearray(records.STRIDE * 368)
        with path.open("wb") as reference, native.open("w") as trace:
            for tick in range(368):
                for driver in range(8):
                    contact = {361: 0, 362: 0, 363: 1, 365: 0, 366: 0}.get(tick, 2)
                    row = (contact, 2, 17, 3, int(tick == 366), int(tick == 360), 5, 6, 0., 0., 0.)
                    reference.write(records.MOON_DRIVER.pack(*row))
                    print("M", 35, tick, driver, *row, sep=",", file=trace)
                    base = tick * records.STRIDE + records.HEADER.size + driver * records.DRIVER.size
                    struct.pack_into("<i", data, base+12, 1)
                    struct.pack_into("<d", data, base+moon.POSITION_OFFSET, 3.5 if tick == 362 else 0.0)
        result = moon.check(path, data, native, [35], [367])
        self.assertEqual(result["status"], "PASS")
        driver = result["races"][0]["drivers"][7]
        self.assertEqual((driver["flights"], driver["pad_ticks"], driver["recovery_ticks"]), (1, 1, 1))
        flight = driver["longest"]
        self.assertEqual((flight["takeoff"], flight["apex"], flight["landing"]), (361, 362, 363))
        self.assertEqual((flight["duration"], flight["apex_z"]), (2, 3.5))
        captured = path.read_bytes()
        for offset, field in ((6 * 4, "p0.mass_bits"), (7 * 4, "p0.gravity_bits")):
            with self.subTest(field=field):
                changed = bytearray(captured)
                changed[offset] ^= 1
                path.write_bytes(changed)
                divergence = moon.check(path, data, native, [35], [367])
                self.assertEqual(divergence["status"], "DIVERGED")
                self.assertEqual(divergence["first_divergence"]["field"], field)
        path.write_bytes(captured[:-1])
        with self.assertRaisesRegex(ValueError, "truncated Moon contacts"):
            moon.check(path, data, native, [35], [367])

    def test_duplicate_settlement_and_wrong_recipient(self):
        self.tables["B"].append(self.tables["B"][8])
        with self.assertRaisesRegex(ValueError, "extra settlement"):
            self.settlement()
        self.tables["B"].pop()
        for i, delta in ((0, 100), (1, -100)):
            n, j, credits, *rest = self.tables["B"][8+i]
            self.tables["B"][8+i] = (n, j, credits+delta, *rest)
        with self.assertRaisesRegex(ValueError, "settled row 0 credits"):
            self.settlement()

    def test_simultaneous_releases_preserve_recipient_sets(self):
        rows = [(1, 0, 7, 5), (1, 0, 9, 5), (1, 0, 6, 9),
                (1, 1, 7, 0), (1, 1, 9, 0), (1, 1, 6, 0)]
        data = bytearray(2 * records.STRIDE)
        for driver, event in [(2, 11), (5, 11)]:
            struct.pack_into("<i", data, records.STRIDE + records.HEADER.size +
                             driver * records.DRIVER.size + 4 * event, 1)
        with self.assertRaisesRegex(ValueError, "unattributed repair"):
            records.pickup_recipients(rows, data, [1])
        struct.pack_into("<i", data, records.STRIDE + records.HEADER.size + 4 * 17, 1)
        self.assertEqual(records.pickup_recipients(rows, data, [1]), [[
            dict(kind="money", slots=[7, 9], recipients=[2, 5], tick=1),
            dict(kind="repair", slots=[6], recipients=[0], tick=1)]])

    def test_invalid_selector_and_matrix(self):
        with self.assertRaisesRegex(ValueError, "selector"):
            records.snapshots(self.root, 1, 2)
        struct.pack_into("<i", self.data, records.HEADER.size + 4*21, 1)
        with self.assertRaisesRegex(ValueError, "destruction matrix"):
            self.settlement()

    def test_desktop_cosmetic_stream_requires_every_tick(self):
        data = bytearray(2 * records.STRIDE)
        struct.pack_into("<I", data, records.STRIDE + 16 * 4, 0xffffffff)
        (self.root / "circuit_ledger.bin").write_bytes(data)
        log = self.root / "process.log"
        log.write_text("versus_cosmetics -1 0\nversus_cosmetics 0 0\nversus_cosmetics 1 2\n")
        self.assertEqual(frames.compare_cosmetics(self.root, self.root, [1]),
                         dict(race=1, tick=1, original=0xffffffff, native=2))
        log.write_text("versus_cosmetics -1 0\nversus_cosmetics 1 4294967295\n")
        with self.assertRaisesRegex(ValueError, "missing native cosmetics"):
            frames.compare_cosmetics(self.root, self.root, [1])

    def test_audio_split_requires_a_second_launch(self):
        log = self.root / "audio_events.txt"
        lamp = "tick=119 call=0x004210a9 id=360 x=0x0 y=0x0\n"
        log.write_text(lamp + "tick=891 call=0x004100f5 id=418 x=0x1 y=0x2\n")
        with self.assertRaisesRegex(ValueError, "missing next-race audio"):
            frames.audio_launches(log)
        log.write_text(log.read_text() + lamp)
        self.assertEqual(frames.audio_launches(log), [[(119, 360), (891, 418)], [(119, 360)]])

    def test_event_frames_require_the_same_gameplay_and_exact_contact_ticks(self):
        control = ledger.case_name("easy", 4, events=True)
        regular = ledger.case_name("easy", 4)
        self.assertNotEqual(control, regular)
        self.assertEqual(ledger.scenario(control), ledger.scenario(regular))
        with self.assertRaises(ValueError):
            ledger.case_name("easy", 2, events=True)
        with self.assertRaises(ValueError):
            ledger.case_name("easy", 4, seed=20000, events=True)
        _, end, _ = ledger.scenario(control)
        ticks = ledger.frame_ticks(control, end)
        self.assertEqual(ticks, tuple(sorted(set(ticks))))
        self.assertTrue(set(ledger.frame_ticks(regular, end)).issubset(ticks))
        data = bytearray(records.STRIDE * (max(t for t, *_ in ledger.EVENTS) + 1))
        columns = [name for name, _ in records.ROW]
        for tick, row, field, before, after in ledger.EVENTS:
            self.assertGreater(tick - 1, ledger.END)  # the second launch overwrites early frames
            self.assertTrue({tick - 1, tick, tick + 1}.issubset(ticks))
            for t, value in ((tick - 1, before), (tick, after)):
                offset = t * records.STRIDE + records.HEADER.size + row * records.DRIVER.size
                struct.pack_into("<i", data, offset + 4 * columns.index(field), value)
        ledger.check_events(data)
        # Place the first pickup one tick late.
        offset = 816 * records.STRIDE + records.HEADER.size + 2 * records.DRIVER.size
        struct.pack_into("<i", data, offset + 4 * columns.index("money.timer"), -819)
        with self.assertRaisesRegex(ValueError, "tick 816, car 2, money.timer"):
            ledger.check_events(data)

    def test_same_tick_cash_requires_one_slot_one_winner_and_a_timer(self):
        name = ledger.case_name("easy", 0, seed=10041)
        self.assertEqual(name, ledger.CONTENTION)
        with self.assertRaises(ValueError):
            ledger.case_name("easy", 1, seed=10041)
        seed, end, _ = ledger.scenario(name)
        ticks = ledger.frame_ticks(name, end)
        self.assertTrue({479, 480, 481, 659, 660, 661}.issubset(ticks))
        env, _ = frames.replay_setup(self.root, name, [], b"", [], 1, ticks, seed=seed)
        self.assertEqual(env["MCR_QA_VERSUS_SEED"], "10041")
        data = bytearray(records.STRIDE * 661)
        columns = [name for name, _ in records.ROW]
        for tick, row, field, before, after in ledger.CONTENTION_EVENTS:
            for t, value in ((tick - 1, before), (tick, after)):
                offset = t * records.STRIDE + records.HEADER.size + row * records.DRIVER.size
                struct.pack_into("<i", data, offset + 4 * columns.index(field), value)
        event = dict(tick=480, kind="money", slots=[0], recipients=[0])
        ledger.check_contention(data, [dict(collections=[event])])
        for update in [dict(tick=481), dict(slots=[1]), dict(recipients=[1]),
                       dict(slots=[0, 1], recipients=[0, 1])]:
            with self.assertRaisesRegex(ValueError, "single release"):
                ledger.check_contention(data, [dict(collections=[dict(event, **update)])])
        offset = 480 * records.STRIDE + records.HEADER.size + records.DRIVER.size
        struct.pack_into("<i", data, offset + 4 * columns.index("money.count"), 1)
        with self.assertRaisesRegex(ValueError, "tick 480, car 1, money.count"):
            ledger.check_contention(data, [dict(collections=[event])])

    def test_wrong_object_slot(self):
        row = (1, 4, 22, 5, 88, 111, 0, 333)
        (self.root / "circuit_pickups.bin").write_bytes(records.PICKUP.pack(*row))
        data = bytes(5 * records.STRIDE)
        self.assertEqual(records.compare_pickups(self.root, {"W": [row]}, data, [4])[0]["money"], 1)
        with self.assertRaisesRegex(ValueError, "pickup slots"):
            records.compare_pickups(self.root, {"W": [(1, 4, 23, *row[3:])]}, data, [4])

    def test_last_render_and_post_elimination_cpu_draws(self):
        render = ((0, 3, 1199, 2, 0x40bfda, 0, 0, 0, 0), None)
        cpu = ((1, 0, 0, 1, 0x41bb62, 1, 0, 9, 7), None)
        self.assertEqual(ledger.postrace_draws([render], 1199, replacements=False), (1, []))
        self.assertEqual(ledger.postrace_draws([render, cpu], 1199, replacements=True), (2, [cpu]))
        for draws, tick, allowed in (([render], 24, True), ([cpu], 1199, False),
                                     ([cpu, render], 1199, True),
                                     ([((1, 2, 0, *cpu[0][3:]), None)], 1199, True),
                                     ([((1, 0, 0, 0, *cpu[0][4:]), None)], 1199, True)):
            with self.subTest(draws=draws, tick=tick, allowed=allowed):
                with self.assertRaisesRegex(ValueError, "trailing RNG"):
                    ledger.postrace_draws(draws, tick, replacements=allowed)

    def test_bounded_rng_channel_does_not_truncate_the_native_comparison(self):
        draws = [((0, 0, 0, 0, 0x4191a7, 0, 0, 10000, 10000), None)]
        draws.extend(((0, 0, 0, 1, 0x421234, i, i, i+1, 7), None) for i in range(513))
        raw = b"".join(struct.pack("<5I", *row[4:9]) for row, _ in draws[:512])
        native = [(0x421234, i, 7, i+1) for i in range(513)]
        self.assertEqual(ledger.verify_gameplay_rng(draws, raw, native, 10000), 513)
        for short_or_long in (raw[:-20], raw+bytes(20)):
            with self.assertRaisesRegex(ValueError, "independent gameplay RNG channel"):
                ledger.verify_gameplay_rng(draws, short_or_long, native, 10000)
        with self.assertRaisesRegex(ValueError, "gameplay RNG row 512"):
            ledger.verify_gameplay_rng(draws, raw, native[:-1], 10000)

    def test_native_rng_and_complete_keyboard_masks(self):
        with self.assertRaisesRegex(ValueError, "RNG row 0 value"):
            records.table_equal("RNG", [(1, 2, 3, 4)], [(1, 2, 4, 4)],
                                ("site", "before", "value", "after"))
        logical = ([(360, 366, 1)], [(360, 372, 9)], [(366, 372, 5)], [(360, 366, 10), (366, 372, 5)])
        encoded = ledger.local.encode_streams(logical, 371)
        masks = ledger.expand_keys(371, encoded, 3)
        self.assertEqual(masks[360], [1, 9 | 128, 128])
        self.assertEqual(masks[371], [0, 9 | 64, 5 | 64])
        with self.assertRaisesRegex(ValueError, "six-tick"):
            ledger.local.encode_streams(([(361, 366, 1)], *logical[1:]), 371)

    def test_motion_and_attribution_are_checked_per_driver(self):
        line = ["0"]*len(records.ROW)
        path = self.root / "native.csv"
        def write():
            path.write_text("".join(f"E,0,0,{i}," + ",".join(line) + "\n" for i in range(8)))
        write()
        self.assertEqual(records.compare_ledger(self.data, path, (0,))["status"], "PASS")
        for index, value in ((0, "1"), (4, "-1"), (6, "1"), (20, "1"), (36, "0.0000011")):
            with self.subTest(field=records.ROW[index][0]):
                line[index] = value
                write()
                difference = records.compare_ledger(self.data, path, (0,))["first_divergence"]
                self.assertEqual(difference["tick"], 0)
                line[index] = "0"

    def test_cancelled_barrier_compares_every_sign_payload_and_driver(self):
        path = self.root / "native.csv"
        first = records.HEADER.size + 34*4
        positive, negative = 0x7ff8000000000000, 0xfff8000000000000
        struct.pack_into("<5Q", self.data, first, negative, negative, 0, positive, positive)

        def compare(values, driver=0):
            path.write_text("".join(
                f"E,0,0,{i}," + "0,"*34 + (values if i == driver else "0,0,0,0,0") + ",0,0\n"
                for i in range(8)))
            return records.compare_ledger(self.data, path, (0,))

        matched = "-ind,-ind,0,+ind,+ind"
        result = compare(matched)
        self.assertEqual(result["status"], "PASS")
        self.assertEqual(result["barrier_states"]["signs"], {"-ind": 1})
        self.assertEqual(compare("-ind,-ind,1,+ind,+ind")["first_divergence"]["field"], "p0.z")
        for row in ("0,0,0,0,0", "+ind,+ind,0,+ind,+ind", "-ind,-ind,0,+ind,-ind",
                    "-nan,-nan,0,nan,nan", "-ind,-ind,nan,+ind,+ind"):
            with self.subTest(row=row), self.assertRaises(ValueError):
                compare(row)
        with self.assertRaises(ValueError):
            compare(matched, 1)
        for invalid in (negative + 1, 0xfff0000000000000, 0):
            struct.pack_into("<Q", self.data, first, invalid)
            with self.subTest(bits=invalid), self.assertRaises(ValueError):
                compare(matched)

    def test_only_exact_positive_indefinite_can_mark_a_lost_height(self):
        path = self.root / "native.csv"
        contacts = self.root / "contacts.bin"
        path.write_text("".join(
            f"M,38,0,{i}," + "0,"*8 + ("+ind" if i == 6 else "0") + ",0,0\n" for i in range(8)))
        data = bytearray(moon.FLEET)
        for bits in (0x7ff8000000000000, 0xfff8000000000000, 0x7ff8000000000001, 0):
            struct.pack_into("<Q", data, 6*records.MOON_DRIVER.size+32, bits)
            contacts.write_bytes(data)
            if bits == 0x7ff8000000000000:
                result = moon.check(contacts, self.data, path, [38], [0])
                self.assertEqual(result["barrier_states"]["first"], (0, 6, "+ind"))
            else:
                with self.subTest(bits=bits), self.assertRaises(ValueError):
                    moon.check(contacts, self.data, path, [38], [0])

    def test_finish_time_order_and_same_tick_ties(self):
        self.assertEqual(ledger.finish_times([(4, 0, 600), (5, 2, 600), (6, 3, 599)]), [5, 5, 6])
        with self.assertRaisesRegex(ValueError, "finish count"):
            ledger.finish_times([(5, 2, 600), (6, 1, 599)])

    def test_unused_fun_limit_may_differ_only_between_circuit_runs(self):
        first = [499, 0, 600, 123, 0, 0, 1]
        def signature(a, b):
            return ledger.finish_digest(struct.pack("<14I", *a, *b))
        baseline = signature(first, first)
        for i in range(7):
            changed = first.copy()
            changed[i] += 1
            self.assertEqual(signature(changed, changed) == baseline, i == 3)
        with self.assertRaisesRegex(ValueError, "Fun limit changed"):
            signature(first, [*first[:3], 988, *first[4:]])

    def test_route_address_relocation_and_invalid_pointer(self):
        # The same segment can reside at different addresses on each launch.
        def project(base, pointer):
            data = bytearray(records.STRIDE)
            struct.pack_into("<I", data, 4, 1)
            struct.pack_into("<I", data, records.HEADER.size + 30*4, pointer)
            signature = sha256()
            sample, = records.original_samples(data, [(base, 3)], signature)
            self.assertEqual(sample.values["p1.segment"], -1)
            return sample.values["p0.segment"], signature.digest()

        first = project(1000, 1060)
        self.assertEqual(first[0], 1)
        self.assertEqual(first, project(0xf0000000, 0xf000003c))
        self.assertNotEqual(first[1], project(1000, 1120)[1])
        for ptr in (999, 1001, 1180):
            with self.assertRaisesRegex(ValueError, "route address"):
                project(1000, ptr)


class LeagueTest(unittest.TestCase):
    def test_restore_controls_reject_another_save_in_the_same_league(self):
        profile = bytearray(0x1a54)
        profile[0x3ae] = 1
        with self.assertRaisesRegex(ValueError, "standard B snapshot"):
            launch.shopping_profile(profile)
        with self.assertRaisesRegex(ValueError, "prepared B shopping control"):
            launch.plan("easy", "0"*64, league=1, profile=profile, shopping=True)
        for league_index in (*launch.PREPARED, *launch.EARNED):
            profile[0x3ae] = league_index
            with self.subTest(league=league_index), self.assertRaisesRegex(ValueError, "promotion"):
                launch.plan("easy", "0"*64, league=league_index, profile=profile)

    @staticmethod
    def journal():
        panel = "".join(f"R,{i},0,0,0,0,0,0\nP,{i},0\n" for i in range(8))
        starts = "".join(f"C,{i},2\nF,{i%5},601\nKEY=360:602:1\nP1KEY=360:602:9\n"
                         f"{panel}Q,0,0,0,0,0,0,0,0\n" for i in range(10))
        return starts + "L,Alpha\nT,promotion,1\nN,5,480\nD,1,1\nKEY=360:481:5\n"

    def test_surviving_profile_controls_and_revisits(self):
        races = league.parse_journal(self.journal(), 2)
        self.assertEqual([r.course for r in races], [0, 1, 2, 3, 4]*2 + [5])
        keys = [r.keys() for r in races]
        self.assertEqual(keys[0][1080:1083], bytes((1, 9, 0)))
        self.assertEqual(keys[-1][1080:1083], bytes((0, 5, 0)))
        contract, config = league.plan("local-2-easy", "0"*64, races, keys)
        self.assertIn("CIRCUIT_RACES=11\n", config)
        self.assertEqual(len(contract["key_sha256"]), 11)
        self.assertEqual([e[1] for e in contract["qa_clicks"] if e[0] == "circuit_rating.bin"],
                         [i*records.RATING.size for i in range(1, 11)])
        for wrong in ("D,0,1", "D,1,0", "D,0,0", "D,1,1\nD,1,1"):
            with self.assertRaisesRegex(ValueError, "promotion binding"):
                league.parse_journal(self.journal().replace("D,1,1", wrong), 2)

    def test_desktop_promotion_reads_each_settlement_and_keeps_the_survivor(self):
        case = "local-2-easy"
        with tempfile.TemporaryDirectory() as folder:
            journal = Path(folder) / "league.txt"
            journal.write_text(self.journal())
            with self.assertRaisesRegex(ValueError, "unknown local promotion"):
                season.local_promotion(journal, 2, "easy")
            with patch.object(season, "digest", return_value=league.CASES[case][2]), \
                    patch.object(season.capture, "validate_observation", return_value=({}, Path(folder))), \
                    patch.object(records, "snapshots", return_value=list(range(32))), \
                    patch.object(records, "accounts", side_effect=lambda n: [(n, i) for i in range(8)]):
                races, frame = season.local_promotion(journal, 2, "easy")
                self.assertEqual(len(races), 11)
                self.assertEqual(races[9].outcome, "promotion")
                self.assertEqual(races[0].accounts[0], (0, 0, 1, 0))
                self.assertEqual(races[9].accounts[15], (1, 7, 29, 7))
                self.assertEqual(races[10].owners, [(1, 1)])
                self.assertEqual(frame.name, "frame_full_000480.ppm")
                journal.write_text(self.journal().replace("D,1,1", "D,0,0"))
                with self.assertRaisesRegex(ValueError, "promotion binding"):
                    season.local_promotion(journal, 2, "easy")

    def test_final_league_finishes_tenth_race_without_an_eleventh_launch(self):
        panel = "".join(f"R,{i},0,0,0,0,0,0\nP,{i},0\n" for i in range(8))
        starts = "".join(f"C,{70+i},1\nF,{35+i%5},601\nKEY=360:602:1\n"
                         f"{panel}Q,0,0,0,0,0,0,0,0\n" for i in range(10))
        profile = bytearray(0x1a54)
        profile[0x3ae] = 7
        for case, suffix in (("moon-win", "T,winner,1\n"), ("moon-loss", "L,Alpha\nT,out,1\n")):
            outcome = league.FINALS[case][0]
            races = league.parse_journal(starts+suffix, 1, outcome=outcome)
            self.assertEqual([r.course for r in races], list(range(35, 40))*2)
            keys = [r.keys() for r in races]
            with self.assertRaisesRegex(ValueError, "unexpected earned promotion"):
                league.plan(case, "0"*64, races, keys, profile=profile)
            with patch.dict(league.FINALS, {case: (outcome, sha256(profile).hexdigest())}):
                contract, _ = league.plan(case, "0"*64, races, keys, profile=profile)
            self.assertEqual(len(contract["key_sha256"]), 10)
            last = contract["qa_clicks"][-1]
            self.assertEqual(last[0], "circuit_rating.bin" if outcome == "winner" else "menu")
            with self.assertRaises(ValueError):
                league.parse_journal(starts+suffix+"N,5,480\n", 1, outcome=outcome)

    def test_terminal_probe_requires_dispatch_after_last_film_return(self):
        def event(phase, resource, match=10):
            return league.TERMINAL.pack(0x31444e45, match, phase, resource, 12345)
        begin, end, menu = event(1, 359), event(2, 359), event(3, 0)
        self.assertEqual(league.verify_terminal(begin+end+menu, "winner")["film_calls"], 1)
        self.assertEqual(league.verify_terminal(menu, "out")["film_calls"], 0)
        for bad in (menu, begin+end, end+begin+menu, begin+menu, begin+end+menu+menu,
                    event(1, 358)+end+menu, event(1, 359, 9)+end+menu, (begin+end+menu)[:-1]):
            with self.assertRaises(ValueError):
                league.verify_terminal(bad, "winner")
        with self.assertRaises(ValueError):
            league.verify_terminal(begin+end+menu, "out")

    def test_cancel_league_requires_all_notices_and_no_promotion(self):
        text = self.journal().split("T,promotion")[0].replace("L,Alpha\n", "")
        text = text.replace("F,", "X,").replace(",601\n", ",1199\n")
        text += "L,Alpha\nL,Bravo\nT,out,2\n"

        def parse(raw):
            return league.parse_journal(raw, 2, outcome="out", cancelled=True)

        races = parse(text)
        keys = [race.keys() for race in races]
        contract, _ = league.plan("cancel-local-2", league.CANCEL_SHIM, races, keys)
        self.assertEqual(contract["cancel_after"], 1200)
        clicks = contract["qa_clicks"]
        self.assertEqual([row[1] for row in clicks if row[0] == "circuit_pause.bin"],
                         [i*league.PAUSE.size for i in range(1, 11)])
        self.assertEqual(clicks[-2:], [["menu", 0, 3000, 320, 457]] * 2)
        with self.assertRaisesRegex(ValueError, "circuit-pause"):
            league.plan("cancel-local-2", "0"*64, races, keys)
        for old, new in (("1199", "1200"), ("X,", "F,"), ("L,Bravo\n", ""),
                         ("L,Alpha\nL,Bravo", "L,Bravo\nL,Alpha"), ("T,out", "T,promotion")):
            with self.subTest(old=old), self.assertRaises(ValueError):
                parse(text.replace(old, new, 1))

    def test_pause_stream_is_per_race_and_exact(self):
        rows = [league.PAUSE.pack(i, 1200) for i in range(1, 11)]
        raw, ends = b"".join(rows), [1199]*10
        self.assertEqual(league.verify_cancellations(raw, ends)["requests"], 10)
        for bad in (raw[:-1], raw+rows[-1], rows[1]+raw[8:], league.PAUSE.pack(1, 1201)+raw[8:]):
            with self.assertRaises(ValueError):
                league.verify_cancellations(bad, ends)
        with self.assertRaises(ValueError):
            league.verify_cancellations(raw, [1198]+ends[1:])

    def test_last_remaining_fourth_driver(self):
        probe = league.Race(5, 371, [[(360, 366, 1), (366, 372, 9)]], [(3, 3)])
        keys = probe.keys()
        self.assertEqual(keys[1080:1083], bytes((0, 64, 0)))
        self.assertEqual(keys[1098:1101], bytes((0, 64, 128)))

    @unittest.skipUnless(sys.platform.startswith("linux"), "Linux Wine runner")
    def test_profile_reserved_before_staging(self):
        with tempfile.TemporaryDirectory() as tmp:
            with ledger.capture.profile_lock(Path(tmp)):
                with self.assertRaisesRegex(ValueError, "another observation"):
                    with ledger.capture.profile_lock(Path(tmp)):
                        self.fail("overlapping access to the same Wine profile")
            with ledger.capture.profile_lock(Path(tmp)):
                pass

    def test_each_profile_save_and_no_local_save(self):
        before = bytes(0x1a54)
        expected = bytearray(before)
        expected[0x3ae] = 1
        self.assertTrue(league.verify_saves(before, expected, expected)["wrote_promotion"])
        self.assertFalse(league.verify_saves(before, before, None)["wrote_promotion"])
        for wrong, native in ((before, expected), (expected, None)):
            with self.assertRaisesRegex(ValueError, "driver 0 profile offset 0x3ae"):
                league.verify_saves(before, wrong, native)
        for slot in range(8):
            bad = bytearray(expected)
            bad[0x613 + slot*0x2e4] = 1
            with self.assertRaisesRegex(ValueError, f"driver {slot} profile"):
                league.verify_saves(before, bad, expected)


class SeasonTest(unittest.TestCase):
    def test_streaming_season_ledger_preserves_every_byte_and_exit_status(self):
        # More than one chunk and more than the kernel pipe capacity.
        command = [sys.executable, "-c", """
import sys
print("pilot summary")
assert sys.argv[1] == "--ledger"
with open(sys.argv[2], "wb") as output:
    output.write(b"E,1,2,3,4\\n" * 200000)
    output.write(b"C,80,39\\n")
raise SystemExit(1)
"""]
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "trace.csv"
            result, trace = season.run_pilot(command, path)
            self.assertEqual(result.returncode, 1)
            if isinstance(trace, season.CompressedLedger):
                self.assertFalse(path.exists())
                self.assertLess(trace.path.stat().st_size, 200000)
            for _ in range(2):
                with trace.open("rb") as stream:
                    self.assertEqual(stream.read(), b"E,1,2,3,4\n" * 200000 + b"C,80,39\n")

    def test_capture_pilot_skips_the_dense_ledger(self):
        result, trace = season.run_pilot(
            [sys.executable, "-c", "import sys; assert sys.argv == ['-c']"], None)
        self.assertEqual(result.returncode, 0)
        self.assertIsNone(trace)

    @staticmethod
    def journal(players):
        seats = max(1, players)
        lines = []
        for i in range(80):
            lines.append(f"C,{i},{seats}")
            if i == 1:
                lines.append(f"U,{seats-1},tires")
            lines.extend(f"D,{j},{j}" for j in range(seats))
            for phase in range(2):
                for row in range(8):
                    lines.append(f"B,{phase},{row},{100*phase+row}" + ",0"*(len(records.ACCOUNT)-1))
            lines.extend(f"A,{j},0,0,0,0,0,0,0,0" for j in range(8))
            lines.append(f"F,{5*(i//10)+i%5},601")
            lines.append("KEY=360:602:1")
            for seat, mask in enumerate((9, 5, 9)[:seats-1], 1):
                lines.append(f"P{seat}KEY=360:602:{mask}")
            for j in reversed(range(8)):
                lines.extend((f"R,{j},0,0,0,0,0,0", f"P,{j},0"))
            lines.append("Q,0,0,0,0,0,0,0,0")
            if i == 79:
                if players:
                    lines.append("L,Bravo")
                lines.append(f"T,winner,{seats}")
            elif i%10 == 9:
                lines.append(f"T,promotion,{seats}")
        return "\n".join(lines)+"\n"

    def test_full_route_binds_accounts_inputs_and_actions_to_each_visit(self):
        for players in (0, 2):
            races = season.parse_journal(self.journal(players), players)
            self.assertEqual(len(races), 80)
            self.assertEqual([r.course for r in races[-10:]], list(range(35, 40))*2)
            self.assertEqual(sum(r.outcome == "promotion" for r in races), 7)
            # A reversed panel must still use participant 7's settled credits.
            self.assertEqual(next(races[-1].results())[7], 107)
            clicks = list(races[1].menu())
            self.assertIn(((184, 106), None, int(bool(players))), clicks)
            self.assertEqual(sum(c[0] == (55, 440) for c in clicks), max(1, players))
            keys = [race.keys() for race in races]
            self.assertEqual(keys[-1][1080:1083], bytes((1, 9 if players else 0, 0)))
            plan, config = season.plan(players, "0"*64, races, keys)
            self.assertIn("CIRCUIT_RACES=81\n", config)
            self.assertEqual(len(plan["key_sha256"]), 80)
            self.assertEqual([a[1] for a in plan["qa_clicks"] if a[0] == "circuit_rating.bin"],
                             [i*records.RATING.size for i in range(1, 81)])
            self.assertEqual(plan["qa_clicks"][-1][0], "menu" if players else "circuit_rating.bin")
            schedule = season.panel_schedule(plan["qa_clicks"], players)
            self.assertEqual(len(schedule), 167 + int(bool(players)))
            self.assertEqual(schedule["results01"][1], (55, 440))
            self.assertEqual(schedule["rating01"][1], (320, 389))
            self.assertEqual(schedule["promotion10"][1], (320, 388))
            self.assertEqual("out80-Bravo" in schedule, bool(players))
            batch, _ = season.plan(players, season.BATCH_SEASON_SHIM, races, keys)
            self.assertEqual(season.panel_schedule(batch["qa_clicks"], players,
                                                   season.BATCH_SEASON_SHIM), schedule)
            self.assertEqual([a[:2]+a[3:] for a in batch["qa_clicks"]],
                             [a[:2]+a[3:] for a in plan["qa_clicks"]])
            self.assertIn(["menu", 0, 5500, 55, 440], batch["qa_clicks"])
            with self.assertRaisesRegex(ValueError, "panel order"):
                season.panel_schedule(batch["qa_clicks"], players)
            with self.assertRaisesRegex(ValueError, "panel order"):
                season.panel_schedule(plan["qa_clicks"][:-1], players)
            with self.assertRaisesRegex(ValueError, "excess"):
                season.panel_schedule(plan["qa_clicks"] + [ledger.PROMOTION], players)
            with self.assertRaisesRegex(ValueError, "missing race inputs"):
                season.plan(players, "0"*64, races, keys[:-1])

    def test_medium_journal_keeps_the_difficulty_and_three_independent_seats(self):
        text = self.journal(3).replace("L,Bravo\nT,winner", "L,Alpha\nL,Bravo\nL,Charlie\nT,out")
        case = season.scenario(3, "out", journal="64be467cd9563cef742205f2a08e2700d156aeb46f147ff358a63b6c124bfbba")
        races = season.parse_journal(text, 3, outcome="out", case=case)
        keys = [r.keys() for r in races]
        self.assertEqual(keys[70][1080:1083], bytes((1, 9, 5)))
        self.assertEqual(season.pilot_args(3, "out"), ["--local-season", "3", "--pilot-start-at", "71", "366"])
        self.assertEqual(case.name, "championship-season-3-medium-loss")
        plan, _ = season.plan(3, season.BATCH_SEASON_SHIM, races, keys)
        self.assertEqual(plan["difficulty"], "medium")
        actions = plan["qa_clicks"]
        self.assertEqual(len(season.menu_schedule(actions, 3)), 240)
        panels = season.panel_schedule(actions, 3, season.BATCH_SEASON_SHIM, outcome="out", case=case)
        self.assertEqual(list(panels)[-3:], ["out80-Alpha", "out80-Bravo", "out80-Charlie"])
        with patch.object(season, "read_journal", return_value=races), \
                self.assertRaisesRegex(ValueError, "desktop difficulty"):
            season.Desktop(Path("journal"), 3, Path("desktop"), difficulty="easy")

        root = season.capture.DIRECTORY / case.name
        argv = ["championship-season", "capture", "--players", "3", "--outcome", "out", "--second"]
        with (
            patch.object(sys, "argv", argv),
            patch.object(season, "replay", return_value=(races, None, None)),
            patch.object(season, "digest", return_value=season.BATCH_SEASON_SHIM),
            patch.object(season.capture, "observation_metadata",
                         side_effect=lambda _: ({}, season.plan(3, season.BATCH_SEASON_SHIM, races, keys)[0])) as admit,
            patch.object(season.capture, "load_seeded_profile", return_value=b"profile"),
            patch.object(season.capture, "capture_observation") as capture,
            patch("builtins.print"),
        ):
            self.assertEqual(season.main(), 0)
        admit.assert_called_once_with(root)
        self.assertEqual(capture.call_args.args[0], root.with_name(root.name + "-repeat"))

    def test_partial_elimination_preserves_charlies_original_channel_and_menu(self):
        blocks = self.journal(3).split("C,")[1:]
        for i, block in enumerate(blocks):
            if i == 69:
                blocks[i] = block.replace("T,promotion,3", "L,Alpha\nL,Bravo\nT,promotion,1")
            elif i >= 70:
                block = block.replace(f"{i},3\n", f"{i},1\n", 1)
                for line in ("D,0,0\n", "D,1,1\n", "P1KEY=360:602:9\n", "P2KEY=360:602:5\n"):
                    block = block.replace(line, "")
                blocks[i] = block.replace("KEY=360:602:1", "KEY=360:602:5").replace(
                    "L,Bravo\nT,winner,3", "L,Charlie\nT,out,1")
        text = "".join("C,"+block for block in blocks)
        races = season.parse_journal(text, 3, outcome="out")
        case = races[0].scenario
        self.assertEqual(case.name, "championship-season-3-medium-loss-immunity")
        self.assertEqual(case.journal, "c32a2a29e66bc2f9637c2e2bf64cc33099ba35177a8eabcfc424a521248fbf99")
        previous = season.scenario(3, "out", journal="7ba036e54c2eac78f5c509799b3ba4e8eb850c0edcc01058e1955ce41ee74b15")
        self.assertEqual(previous.name, "championship-season-3-medium-loss-partial")
        self.assertEqual(races[69].owners, [(0, 0), (1, 1), (2, 2)])
        self.assertEqual(races[70].owners, [(2, 2)])
        self.assertEqual(races[70].keys()[1080:1083], bytes((0, 0, 5)))
        self.assertEqual(list(races[70].menu()), [(season.START, None, 2)])
        plan, _ = season.plan(3, season.BATCH_SEASON_SHIM, races, [r.keys() for r in races])
        panels = season.panel_schedule(plan["qa_clicks"], 3, season.BATCH_SEASON_SHIM,
                                       outcome="out", case=case)
        self.assertIn("out70-Alpha", panels)
        self.assertIn("out70-Bravo", panels)
        self.assertEqual(list(panels)[-1], "out80-Charlie")
        menus = season.menu_schedule(plan["qa_clicks"], 3, case=case)
        self.assertEqual(len(menus), 220)
        self.assertIn("menu71-p1", menus)
        self.assertNotIn("menu71-p2", menus)
        with tempfile.TemporaryDirectory() as folder:
            journal = Path(folder) / "journal.txt"
            journal.write_text(text)
            with patch.object(season, "digest", return_value=case.journal):
                self.assertEqual(season.read_journal(journal, 3)[70].owners, [(2, 2)])
        for before, after in (("C,70,1\nD,2,2", "C,70,1\nD,2,0"),
                              ("C,70,1\nD,2,2", "C,70,1\nD,0,2"),
                              ("C,70,1\nD,2,2", "C,70,1\nD,2,2\nD,0,0"),
                              ("L,Alpha\nL,Bravo", "L,Bravo\nL,Alpha"),
                              ("T,promotion,1", "T,promotion,3"), ("T,out,1", "T,out,3")):
            with self.subTest(before=before), self.assertRaises(ValueError):
                self.assertIn(before, text)
                season.parse_journal(text.replace(before, after, 1), 3, outcome="out")

    def test_four_seat_loss_retains_four_inputs_and_dismissals(self):
        text = self.journal(4).replace(
            "L,Bravo\nT,winner", "L,Alpha\nL,Bravo\nL,Charlie\nL,Delta\nT,out")
        races = season.parse_journal(text, 4, outcome="out")
        keys = [race.keys() for race in races]
        # Seat four's throttle and right input use the high bits of the two
        # secondary channels, which retain their own steering and throttle.
        self.assertEqual(keys[-1][1080:1083], bytes((1, 9 | 64, 5 | 128)))
        self.assertEqual(season.pilot_args(4, "out"), ["--local-season", "4"])
        plan, _ = season.plan(4, season.BATCH_SEASON_SHIM, races, keys)
        actions = plan["qa_clicks"]
        self.assertEqual(len(season.menu_schedule(actions, 4)), 320)
        panels = season.panel_schedule(actions, 4, season.BATCH_SEASON_SHIM, outcome="out")
        self.assertEqual(list(panels)[-4:],
                         ["out80-Alpha", "out80-Bravo", "out80-Charlie", "out80-Delta"])
        with self.assertRaisesRegex(ValueError, "incomplete race 1"):
            season.parse_journal(text.replace("P3KEY=360:602:9\n", "", 1), 4, outcome="out")

    def test_final_loss_requires_both_notices_and_no_movie(self):
        text = self.journal(2).replace("L,Bravo\nT,winner", "L,Alpha\nL,Bravo\nT,out")
        races = season.parse_journal(text, 2, outcome="out")
        plan, _ = season.plan(2, season.BATCH_SEASON_SHIM, races, [r.keys() for r in races])
        actions = plan["qa_clicks"]
        panels = season.panel_schedule(actions, 2, season.BATCH_SEASON_SHIM, outcome="out")
        self.assertEqual(list(panels)[-2:], ["out80-Alpha", "out80-Bravo"])
        self.assertEqual(panels["out80-Bravo"][0], len(actions))
        self.assertNotEqual(plan["journal_sha256"], season.scenario(2).journal)
        self.assertEqual(season.pilot_args(2, "out"), ["--local-season", "2"])
        with self.assertRaises(ValueError):
            season.panel_schedule(actions[:-1], 2, season.BATCH_SEASON_SHIM, outcome="out")
        with self.assertRaises(ValueError):
            season.parse_journal(text, 2)
        with self.assertRaises(ValueError):
            season.parse_journal(text.replace("L,Alpha\nL,Bravo", "L,Bravo\nL,Alpha"),
                                 2, outcome="out")
        terminal = league.TERMINAL.pack(0x31444e45, 80, 3, 0, 123)
        self.assertEqual(league.verify_terminal(terminal, "out", race_number=80)["film_calls"], 0)
        with self.assertRaises(ValueError):
            league.verify_terminal(terminal, "winner", race_number=80)

    @unittest.skipIf(np is None, "NumPy is required for the RGB565 comparison")
    def test_viewport_owner_swap_preserves_colors_but_changes_both_views(self):
        original = np.zeros((480, 640), dtype=np.uint16)
        boxes = dict(frames.regions(2))
        native = original.copy()
        for view, expected, swapped in (("p0.world", 13, 23), ("p1.world", 23, 13)):
            x, y, width, height = boxes[view]
            original[y:y + height, x:x + width] = expected
            native[y:y + height, x:x + width] = swapped
        self.assertTrue(np.array_equal(np.bincount(original.ravel()),
                                       np.bincount(native.ravel())))
        with patch.object(frames, "rgb565", side_effect=(original, native)):
            captures = frames.frame_regions(Path("original"), Path("native"), 2)
        for view in ("p0.world", "p1.world"):
            self.assertEqual(captures[view]["mismatch"], captures[view]["pixels"])
        for view in ("p0.status", "p1.status"):
            self.assertEqual(captures[view]["mismatch"], 0)

    @unittest.skipIf(np is None, "NumPy is required for the RGB565 comparison")
    def test_pointer_phase_explains_only_the_rendered_pixels(self):
        native = np.zeros((64, 64), dtype=np.uint16)
        phases = np.zeros((16, 32, 32), dtype=np.uint16)
        phases[:, 4, 7] = np.arange(1, 17)
        self.assertIsNone(frames.pointer_comparison(native, native, (4, 9), phases)["phase"])
        original = native.copy()
        original[13, 11] = 5
        comparison = frames.pointer_comparison(original, native, (4, 9), phases)
        self.assertEqual((comparison["phase"], comparison["residual"]), (4, 0))
        original[13, 12] = 1
        original[0, 0] = 1
        comparison = frames.pointer_comparison(original, native, (4, 9), phases)
        self.assertEqual((comparison["outside"], comparison["residual"]), (1, 2))
        with self.assertRaisesRegex(ValueError, "bad pointer"):
            frames.pointer_comparison(original, native, (33, 9), phases)

    def test_local_promotion_panels_follow_the_actual_notices(self):
        for players, notices in ((2, []), (4, ["Alpha", "Bravo", "Delta"])):
            actions = []
            for number in range(1, 11):
                actions.append(["menu", 0, 3500, 55, 440])
                actions += ledger.panel_clicks(number, notices if number == 10 else (),
                                               promotion=number == 10)
            panels = season.panel_schedule(actions, players, promotion_notices=notices)
            self.assertEqual(len(panels), 21 + len(notices))
            self.assertEqual(panels["promotion10"], (len(actions), (320, 457 if notices else 388)))
            if notices:
                self.assertEqual(panels["out10-Alpha"][1], (320, 388))
                self.assertEqual(panels["out10-Delta"][1], (320, 457))
            with self.assertRaisesRegex(ValueError, "panel order"):
                season.panel_schedule(actions[:-1], players, promotion_notices=notices)
            with self.assertRaisesRegex(ValueError, "missing or excess"):
                season.panel_schedule(actions + [ledger.ELIMINATION], players, promotion_notices=notices)

    def test_menu_schedule_tracks_each_start_including_the_first_buyer(self):
        start = ["menu", 0, 5500, *season.START]
        buy = ["menu", 0, 5500, 440, 432]
        actions = [buy, start, buy, start] + ledger.panel_clicks(1, ())
        for number in range(2, 81):
            actions.extend([start, start])
            actions.extend(ledger.panel_clicks(number, (), promotion=number % 10 == 0 and number < 80))
        menus = season.menu_schedule(actions, 2)
        self.assertEqual(len(menus), 160)
        self.assertEqual(menus["menu01-p1"], (1, 2, (440, 432)))
        self.assertEqual(menus["menu01-p2"], (1, 4, (440, 432)))
        self.assertEqual(menus["menu02-p1"], (2, 7, (320, 388)))
        self.assertEqual(menus["menu02-p2"], (2, 8, season.START))
        self.assertEqual(menus["menu11-p1"][2], (320, 455))
        for broken in (actions[2:], actions[:1]+[start]+actions[1:], actions[:-2],
                       actions+[start], actions[1:]):
            with self.assertRaises(ValueError):
                season.menu_schedule(broken, 2)

    @unittest.skipIf(np is None, "requires numpy")
    def test_menu_screen_compares_preview_cursor_and_static_pixels_together(self):
        images = np.zeros((3, 480, 640), dtype="<u2")
        bank = np.zeros((256, 128, 256), dtype="<u2")
        bank[:, 0, 0:2] = np.arange(256)[:, None]
        pointer = np.zeros((16, 32, 32), dtype="<u2")
        pointer[:, 0, 0] = np.arange(1, 17)
        xy = (55, 440)
        key = ("menu", xy)
        tiles = {key: (np.zeros_like(pointer[0]), pointer)}
        left, top, right, bottom = frames.PREVIEW_BOX
        for i, state in enumerate((0, 144, 33)):
            images[i, top:bottom, left:right] = bank[state]
            images[i, 440, 55] = pointer[4*i, 0, 0]

        def compare(version=season.DESKTOP_V2):
            menus = {"menu02-p2": (2, 8, xy)}
            with patch.object(frames, "rgb565", side_effect=images), patch.object(frames, "digest"), \
                    patch.object(frames, "course_phases", return_value=bank), patch.object(season, "digest"), \
                    patch.object(frames, "pointer_templates", return_value=(tiles, {key: "clean"})):
                return season.compare_menus([Path("a"), Path("b")], Path("n"), menus,
                                            None, None, None, version)

        result = compare()
        self.assertEqual((result["menu_scope"], result["menu_failures"]), ("full", []))
        item = result["menus"]["menu02-p2"]
        self.assertEqual([v["phase"] for v in item["pointer"].values()], [0, 4, 8])
        self.assertTrue(item["preview"]["repeat"]["reverse"])
        images[2, 112, 72] ^= 1
        self.assertEqual(compare()["menu_failures"], ["menu02-p2"])
        images[2, 112, 72] ^= 1
        images[1, top, left] ^= 1
        self.assertEqual(compare()["menu_failures"], ["menu02-p2"])
        legacy = compare(season.DESKTOP_V1)
        self.assertEqual((legacy["menu_scope"], legacy["menu_failures"]),
                         ("original-previews-only", ["menu02-p2"]))
        with self.assertRaises(ValueError):
            compare("invalid")

    @unittest.skipIf(np is None, "requires numpy")
    def test_course_preview_requires_one_complete_phase_of_the_expected_course(self):
        phases = np.zeros((256, 128, 256), dtype="<u2")
        phases[:, 0, 0] = np.arange(256)
        phases[:, -1, -1] = np.arange(256)

        def render(command, **kwargs):
            _, mode, _, target, index = command
            self.assertEqual((mode, index), ("championship", "2"))
            phases.tofile(target)

        with patch.object(frames.subprocess, "run", side_effect=render):
            bank = frames.course_phases("preview", "dat", 2)
        x1, y1, x2, y2 = frames.PREVIEW_BOX
        panel = np.zeros((480, 640), dtype=np.uint16)
        panel[y1:y2, x1:x2] = phases[177]
        self.assertEqual(frames.course_comparison(panel, bank),
                         dict(reverse=True, phase=98, exact_states=1, residual=0))
        panel[y1, x1] = 135
        self.assertEqual(frames.course_comparison(panel, bank)["residual"], 1)
        panel[y1:y2, x1:x2] = 0xffff
        self.assertEqual(frames.course_comparison(panel, bank)["residual"], 256 * 128)
        with self.assertRaisesRegex(ValueError, "bad course preview"):
            frames.course_comparison(panel, bank[:-1])

    @unittest.skipIf(np is None, "requires numpy")
    def test_dismissal_pointer_uses_every_visible_row(self):
        panel = np.zeros((480, 640), dtype=np.uint16)
        panel[479, 327] = 41
        panel[479, 0] = 42

        def render(command, **kwargs):
            _, mode, _, output, source = command
            self.assertEqual(mode, "pointer")
            data = np.fromfile(source, dtype="<u2")
            self.assertEqual(data[:2].tolist(), [320, 457])
            self.assertEqual(data[2+22], 42)
            tile = data[34:].reshape(32, 32)
            self.assertEqual(tile[22, 7], 41)
            self.assertFalse(tile[23:].any())
            bank = np.stack([tile]*16)
            bank[:, 22, 7] = np.arange(1, 17)
            bank.tofile(output)

        with patch("analysis.qa_harness.drive_oracle.verify_dat"), \
             patch.object(frames, "rgb565", return_value=panel), \
             patch.object(frames.subprocess, "run", side_effect=render):
            mouse = (320, 457)
            [(base, phases)] = frames.pointer_tiles("preview", "dat", [("notice", mouse)])
            self.assertEqual(base.shape, (23, 32))
            self.assertEqual(phases.shape, (16, 23, 32))
            with self.assertRaisesRegex(ValueError, "outside panel"):
                frames.pointer_tiles("preview", "dat", [("notice", (320, 480))])
        capture = panel.copy()
        capture[479, 327] = 5
        fitted = frames.pointer_comparison(capture, panel, mouse, phases)
        self.assertEqual((fitted["phase"], fitted["residual"]), (4, 0))
        capture[479, 328] = 1
        self.assertEqual(frames.pointer_comparison(capture, panel, mouse, phases)["residual"], 1)

    @unittest.skipIf(np is None, "requires numpy")
    def test_three_different_pointer_phases_and_a_native_only_error(self):
        background = np.zeros((32, 32), dtype=np.uint16)
        phases = np.zeros((16, 32, 32), dtype=np.uint16)
        phases[:, 5, 7] = np.arange(1, 17)
        captures = np.zeros((3, 480, 640), dtype=np.uint16)
        captures[:, 105, 207] = (2, 8, 11)
        # A name differs from the generic template above the pointer.
        # All three live panels have the same four foreground pixels.
        captures[:, 100, 201:205] = 0x10a2
        pointer = ((200, 100), (background, phases))

        def compare():
            with patch.object(frames, "rgb565", side_effect=captures), patch.object(frames, "digest"):
                return frames.panel_comparison(range(3), {}, pointer=pointer)["pointer"]

        fitted = compare()
        self.assertEqual([v["phase"] for v in fitted.values()], [1, 7, 10])
        self.assertFalse(any(v["residual"] for v in fitted.values()))
        captures[2, 109, 215] = 1
        fitted = compare()
        self.assertEqual([v["residual"] for v in fitted.values()], [0, 0, 1])
        captures[0, 100, 202] ^= 1
        self.assertGreater(compare()["primary"]["residual"], 0)

    def test_incomplete_season_or_reassigned_row(self):
        valid = self.journal(2)
        for before, after in (("D,1,1", "D,0,1"), ("U,1,tires", "U,2,tires"),
                              ("A,7,", "A,6,"), ("B,1,7,", "B,1,6,"),
                              ("F,0,601", "F,5,601"), ("L,Bravo", "L,Alpha"),
                              ("T,promotion,2", "T,winner,2"), ("T,winner,2\n", "")):
            with self.subTest(before=before), self.assertRaises(ValueError):
                season.parse_journal(valid.replace(before, after, 1), 2)
        terminal = b"".join(league.TERMINAL.pack(0x31444e45, 80, phase, resource, 123)
                            for phase, resource in ((1, 359), (2, 359), (3, 0)))
        self.assertTrue(league.verify_terminal(terminal, "winner", race_number=80)["frontend_dispatch"])
        with self.assertRaisesRegex(ValueError, "wrong ending"):
            league.verify_terminal(terminal, "winner", race_number=10)


class WindowTraceTest(unittest.TestCase):
    @staticmethod
    def log(wayland=False):
        native = ("driver=wayland x11_window=0 wayland_surface=0x12 wayland_toplevel=0x34"
                  if wayland else "driver=x11 x11_window=123 wayland_surface=0 wayland_toplevel=0")
        row = f"window_trace sdl_id=2 {native} renderer=opengl display=1 pos=0,0 size=640x480 flags=1"
        return "\n".join(("window_event sdl_id=2 type=514", row+" phase=renderer-created",
                          "window_event sdl_id=3 type=537", row+" phase=enter-race",
                          "window_gl create=0x9 sdl_id=2", "window_gl destroy=0x9 sdl_id=2",
                          row+" phase=return-from-race", "window_event sdl_id=2 type=515",
                          "window_event sdl_id=2 type=537"))

    def test_one_window_and_balanced_gl_context_per_race(self):
        trace = self.log()
        self.assertEqual(verify_handoffs(trace, 1, xid=123), ("2", "123"))
        for old, new in (("x11_window=123", "x11_window=124"), ("size=640x480", "size=800x600"),
                         ("destroy=0x9", "destroy=0x8"), ("create=0x9", "create=0x0"),
                         ("sdl_id=3 type=537", "sdl_id=3 type=514"),
                         ("type=515", "type=515\nwindow_event sdl_id=2 type=515"),
                         ("phase=return-from-race", "phase=enter-race")):
            with self.subTest(old=old), self.assertRaises(ValueError):
                verify_handoffs(trace.replace(old, new, 1), 1, xid=123)
        with self.assertRaises(ValueError):
            verify_handoffs(trace, 2, xid=123)

    def test_wayland_placement_can_change_but_surface_and_toplevel_cannot(self):
        trace = self.log(True).replace("display=1", "display=2", 1)
        self.assertEqual(verify_handoffs(trace, 1), ("2", "0x12", "0x34"))
        for address in ("0x12", "0x34"):
            with self.assertRaisesRegex(ValueError, "window or renderer"):
                verify_handoffs(trace.replace(address, "0xab", 1), 1)

    def test_rejects_primary_window_hiding_before_first_trace_snapshot(self):
        trace = self.log().replace("type=514\n", "type=514\nwindow_event sdl_id=2 type=515\n", 1)
        with self.assertRaisesRegex(ValueError, "unexpected SDL window events"):
            verify_handoffs(trace, 1, xid=123)

    def test_renderer_replacement_is_rejected_even_if_driver_is_unchanged(self):
        trace = self.log().replace("renderer=opengl", "renderer=opengl renderer_instance=0x42")
        self.assertEqual(verify_handoffs(trace, 1, xid=123), ("2", "123"))
        for replacement in ("renderer_instance=0x43 ", ""):
            with self.subTest(replacement=replacement), self.assertRaisesRegex(ValueError, "renderer instance"):
                verify_handoffs(trace.replace("renderer_instance=0x42 ", replacement, 1), 1, xid=123)
        with self.assertRaisesRegex(ValueError, "missing renderer instance"):
            verify_handoffs(trace.replace("renderer_instance=0x42", "renderer_instance=0"), 1, xid=123)


if __name__ == "__main__":
    unittest.main()
