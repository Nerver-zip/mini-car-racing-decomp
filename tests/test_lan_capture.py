"""Synthetic checks plus an optional check of the canonical call targets."""
import hashlib
import struct
import sys
import tempfile
from pathlib import Path
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from analysis.qa_harness import lan_original as capture, lan_ticks
from analysis.qa_harness.lan_pilot import Pilot


def record(*, tick=1, count=2, ms=1, request=0, steer=0):
    words = [1, tick, ms, 0, 0, 0, 3, count, request, 0, 42, 1, 9, 1, 0, 0] + [0]*320
    words[16+40+10] = steer
    return lan_ticks.ROW.pack(*words)


class TickComparison(unittest.TestCase):
    def test_missing_seat_is_distinct_from_a_neutral_update(self):
        from analysis.qa_harness import lan_differential as cross
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            trace = bytearray(b"LNP3" + b"".join(record(tick=t) for t in (0, 0, 1, 2, 3, 4)))
            for i, model in enumerate((266, 280)):
                struct.pack_into("<I", trace, 4+4*(16+40*i+22), model)
            (path / "lan.bin").write_bytes(trace)
            data = b"LND1" + lan_ticks.DELIVERY.pack(1, 0, 1, 0)
            stream = path / "delivery.bin"
            stream.write_bytes(data + lan_ticks.DELIVERY.pack(1, 4, 3, 0))
            a = lan_ticks.deliveries(path, 1)
            self.assertEqual(cross.instructions(trace, a), ["1 0 0 0\n", "1 0 0 512\n1 4 0 0\n"])
            self.assertEqual(lan_ticks.compare_delivery(a, a[:1])["first"]["tick"], 4)
            for bad in (data, data+b"x", data+lan_ticks.DELIVERY.pack(1, 4, 2, 2),
                        data+lan_ticks.DELIVERY.pack(1, 4, 4, 0), data+lan_ticks.DELIVERY.pack(1, 8, 1, 0)):
                stream.write_bytes(bad)
                with self.assertRaises(ValueError):
                    lan_ticks.deliveries(path, 1)

    def test_championship_commands_and_retirement_boundary(self):
        from analysis.qa_harness import lan_differential as cross
        frames = [bytearray(record(tick=t, count=8)) for t in (0, 0, 1, 2, 3, 4)]
        for seat, model in enumerate((280, 266)):
            base = 16+40*seat
            struct.pack_into("<I", frames[0], 4*(base+22), model)
            struct.pack_into("<I", frames[-1], 4*(base+15), 7-seat)
            struct.pack_into("<I", frames[-1], 4*(base+27), 1)
        struct.pack_into("<I", frames[-1], 14*4, 2)
        trace = b"LNP3"+b"".join(frames)
        self.assertEqual(cross.retire_at(trace), 4)
        self.assertEqual(cross.instructions(trace, championship=True), ["1 0 0 0\n"]*2)
        with self.assertRaises(ValueError):
            cross.instructions(trace)
        for field, value in ((1, 5), (14, 3), (16+15, 6), (16+27, 0), (16+40+16, 1)):
            last = frames[-1].copy()
            struct.pack_into("<I", last, 4*field, value)
            with self.assertRaises(ValueError):
                cross.retire_at(b"LNP3"+b"".join(frames[:-1])+last)

    def test_first_league_rejects_missing_or_crossed_local_notice(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            (path/"out.png").write_bytes(b"edited")
            out = dict(expected="game_over out_alpha", frame="out.png", sha256="0"*64)
            main = dict(expected="main")
            for role, shots in (("guest", [out, main]), ("mcr03", [out]), ("guest", [main])):
                with self.assertRaisesRegex(ValueError, "missing local elimination"):
                    lan_ticks.elimination_screen(path, shots, role)
            with self.assertRaisesRegex(ValueError, "modified elimination"):
                lan_ticks.elimination_screen(path, [out, main], "mcr03")

    def test_first_league_replay_rejects_changed_session(self):
        from analysis.qa_harness import lan_differential as cross
        source = {"scenario": "league", "capture": "inputs"}

        def race(_, number=1):
            frames = [bytearray(record(tick=t, count=8)) for t in (0, 0, 1, 2, 3, 4)]
            for frame in frames:
                struct.pack_into("<I", frame, 0, number)
            for seat, model in enumerate((266, 280)):
                base = 16+40*seat
                struct.pack_into("<I", frames[0], 4*(base+22), model)
                struct.pack_into("<I", frames[-1], 4*(base+15), 7-seat)
                struct.pack_into("<I", frames[-1], 4*(base+27), 1)
            struct.pack_into("<I", frames[-1], 14*4, 2)
            seed = 14 if number == wrong else 17
            return b"LNP3"+b"".join(frames), source, {"a": {"seed_inferred": seed}}, {}

        wrong = None
        with patch.object(cross, "verified_original", side_effect=race):
            route, seed, keys, swap, _, pauses = cross.plan(Path("."))
            self.assertEqual((route, seed, swap, pauses), ("league", 17, False, [4]*10))
            self.assertEqual(keys, ["".join(f"{i} 0 0 0\n" for i in range(1, 11))]*2)
            wrong = 7
            with self.assertRaisesRegex(ValueError, "changed Championship"):
                cross.plan(Path("."))

    def test_objective_stream(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            frames = [bytearray(record(tick=i)) for i in (0, 0, 1)]
            for frame in frames:
                struct.pack_into("<I", frame, 4*4, 2)
            (path / "lan.bin").write_bytes(b"LNP3" + b"".join(frames))
            stream = b"LNF2"+b"".join(lan_ticks.FUN.pack(1, tick, 2, 10, 0, 0, 1, 0, 0, 0, 90)
                                       for tick in (0, 0, 1))
            (path / "goals.bin").write_bytes(stream)
            rows = lan_ticks.goals(path, 1)
            self.assertEqual(rows[-1]["keep_counter"], 90)
            for variant, owner, xyz, counter in ((0, 1, 0, 0), (2, 2, 0, 240),
                                                 (0, 0xffffffff, 1, 0), (1, 0, 0, 1)):
                raw = bytearray(stream)
                struct.pack_into("<I", raw, 12, variant)
                struct.pack_into("<II", raw, 28, owner, xyz)
                struct.pack_into("<I", raw, 44, counter)
                (path / "goals.bin").write_bytes(raw)
                with self.assertRaises(ValueError):
                    lan_ticks.goals(path, 1)
            for corrupt in (stream[:-1], stream[4:], stream[:-44], stream + stream[4:48],
                            stream[:8]+b"\1"+stream[9:]):
                (path / "goals.bin").write_bytes(corrupt)
                with self.assertRaises(ValueError):
                    lan_ticks.goals(path, 1)

    def test_seed_inversion(self):
        for seed in (0, 1, 0xffffffff, 25743):
            state = seed
            for count in range(321):
                state = (214013 * state + 2531011) & 0xffffffff
                self.assertEqual(lan_ticks.raw_seed(state, count), seed)

    def test_round_boundaries_and_repeat_mismatch(self):
        race = b"LNP3" + record(tick=0)*2 + record()
        another = bytearray(race)
        for index in range(3):
            struct.pack_into("<I", another, 4+index*lan_ticks.ROW.size, 2)
        self.assertEqual(lan_ticks.select_round(race+another[4:], 2), another)
        self.assertEqual(lan_ticks.select_round(race+another[4:], 1), race)
        # Never allow a corrupt header in a later, unselected round.
        struct.pack_into("<I", another, 4+7*4, 9)
        with self.assertRaisesRegex(ValueError, "invalid active"):
            lan_ticks.select_round(race+another[4:], 1)
        self.assertEqual(lan_ticks.compare(race, race+record(tick=2),
                                           repeat=True)["first"]["field"], "length")

    def test_separate_local_and_shared_fields(self):
        first = b"LNP3" + record(request=5)
        second = b"LNP3" + record(ms=30, request=9)
        self.assertEqual(lan_ticks.compare(first, second)["mismatches"], 0)
        result = lan_ticks.compare(first+record(tick=2), second+record(tick=2, steer=1))
        self.assertEqual(result["first"], dict(row=2, tick=2, field="car[1].steer",
                                               left="0x0", right="0x1", xor="0x1"))

    def test_cosmetic_difference_cannot_hide_crossed_commands(self):
        left = b"LNP3" + record()
        right = bytearray(b"LNP3"+record(steer=1))
        struct.pack_into("<I", right, 4+10*4, 0)
        result = lan_ticks.compare(left, right)
        self.assertEqual(result["first"]["field"], "effects_rng")
        self.assertEqual(result["mismatches"], 1)
        self.assertEqual(result["field_counts"], {"effects_rng": 1, "car[1].steer": 1})

    def test_reject_holes_and_invalid_rounds(self):
        start = b"LNP3" + record(tick=0)
        race = start + record(tick=0) + record()
        self.assertEqual(lan_ticks.select_round(race, 1), race)
        for malformed in (start, start + record(), race + record(tick=3),
                          race + record(), race[:-2]):
            with self.assertRaises(ValueError):
                lan_ticks.select_round(malformed, 1)
        with self.assertRaises(ValueError):
            lan_ticks.select_round(race, 2)

    def test_reject_incomplete_data(self):
        stream = b"LNP3" + record()
        for other in (stream[:-1], stream[4:], stream+record(tick=2),
                      b"LNP3", b"LNP3"+record(count=0), b"LNP3"+record(count=9)):
            with self.assertRaises(ValueError):
                lan_ticks.compare(stream, other)

    def test_gate_requires_runout_and_unique_classification(self):
        def frame(timer, count, place):
            data = bytearray(record(tick=0))
            struct.pack_into("<II", data, 14*4, count, timer)
            struct.pack_into("<I", data, (16+40+15)*4, place)
            return data
        start = b"LNP3" + frame(600, 0, 0)
        lan_ticks.complete_round(start + frame(1, 2, 1), 2)
        for end in (frame(2, 2, 1), frame(1, 2, 0), frame(1, 1, 1), frame(1, 2, 3)):
            with self.assertRaises(ValueError):
                lan_ticks.complete_round(start + end, 2)


class PairSafety(unittest.TestCase):
    def test_host_and_guest_must_observe_each_other_before_ready(self):
        class Fixture(capture.Pair):
            def browse(self, peer):
                events.append((peer, "browse"))

            def command(self, line, timeout=15):
                events.append(("runner", line))

            def click(self, peer, xy, after, delay=.38):
                events.append((peer, xy))
                self.expect(peer, after)

            def expect(self, peer, labels, timeout=16):
                events.append((peer, labels))

        events = []
        pair = Fixture(ROOT, None, 0)
        pair.join()
        pair.ready()
        pair.quit_lobby()
        self.assertEqual(events, [
            ("mcr03", "browse"), ("mcr03", (370, 396)), ("mcr03", "lobby modes ok"),
            ("runner", "spawn guest"), ("guest", "browse"), ("mcr03", "lobby modes ok"),
            ("guest", (220, 396)), ("guest", "lobby ready"),
            ("mcr03", "lobby modes kick blocked"), ("guest", (441, 448)),
            ("guest", "lobby blocked"), ("mcr03", "lobby modes kick ok"),
            ("mcr03", (565, 448)), ("mcr03", "confirm"), ("guest", "lobby blocked"),
            ("mcr03", (231, 299)), ("mcr03", "main"), ("guest", "host_quit"),
            ("guest", (320, 292)), ("guest", "main")])

    def test_timeout_and_driver_failure(self):
        with tempfile.TemporaryDirectory() as out, patch.object(capture.subprocess, "Popen") as proc:
            proc.poll.return_value = None
            pair = capture.Pair(Path(out), proc, 0)
            with self.assertRaisesRegex(RuntimeError, "timed out"):
                pair.command("games")
            pair.deadline = float("inf")
            pair.log.write_text("RuntimeError: missing desktop")
            with self.assertRaisesRegex(RuntimeError, "missing desktop"):
                pair.command("games")

    def test_pilot_identifies_the_row_by_motion(self):
        for owner in (0, 1):
            host, guest = [Pilot([(0., 1.)], is_guest) for is_guest in (False, True)]
            frame = next(lan_ticks.rows(b"LNP3"+record(tick=412)))
            self.assertEqual((host.steer(frame), guest.steer(frame)), (1, 0))
            frame["cars"][owner]["throttle"] = 0x3f800000
            self.assertEqual((host.steer(frame), guest.steer(frame)), (5, 0))
            self.assertEqual((host.row, guest.row), (owner, 1-owner))
            frame["tick"] = 576
            self.assertEqual(guest.steer(frame), 5)

    def test_canonical_observation_sites(self):
        path = ROOT / "original/asphalt-duell/AsphaltDuell.exe"
        if not path.exists():
            self.skipTest("canonical EXE absent")
        data = path.read_bytes()
        self.assertEqual(hashlib.sha256(data).hexdigest(),
                         "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af")
        pe, = struct.unpack_from("<I", data, 0x3c)
        count, = struct.unpack_from("<H", data, pe+6)
        optional, = struct.unpack_from("<H", data, pe+20)
        sections = [struct.unpack_from("<III", data, pe+24+optional+40*i+12)
                    for i in range(count)]
        for rva, target in ((0x1f4f3, 0x201b0), (0x1f62a, 0x480e0), (0x1f6ed, 0x201b0),
                            (0x480ea, 0x355b0)):
            offset, = [at + rva - base for base, size, at in sections if base <= rva < base+size-4]
            op, rel = struct.unpack_from("<Bi", data, offset)
            self.assertEqual((op, rva+5+rel), (0xe8, target))


if __name__ == "__main__":
    unittest.main()
