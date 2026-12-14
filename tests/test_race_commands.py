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
from analysis.qa_harness import circuit_launch, versus_grid
from analysis.qa_harness.versus_setup import compare_setup
from analysis.qa_harness.versus_grid import (target_slots_in_order, collision_trace_summary, collision_summaries,
                                             compare_probes, PROBE_FIELDS, compare_effects, EFFECT_FIELDS,
                                             scene_debris, PARTICLE, compare_effect_frame)
from analysis.qa_harness.state_oracle import Sample
from analysis.qa_harness import versus_grid_rematch as rematch_grid, versus_jump, versus_late_grid, versus_rematch
from analysis.qa_harness.versus_replay import independent_plan
from analysis.qa_harness.cpu_comparison import compare_objects, native_objects


class GridTests(unittest.TestCase):
    def test_profile_matrix_requires_all_levels_and_preserves_raw_words(self):
        from analysis.qa_harness import championship_profiles as profiles

        rows = [(level, profile, [level * 64 + profile] * len(circuit_launch.PARAMETERS))
                for level in range(3) for profile in range(64)]
        lines = [",".join(map(str, ["V", profile, *words])) for _, profile, words in rows]
        self.assertEqual(profiles.compare(rows, lines)["words"], 3072)
        for bad in (lines[:-1], lines[::-1], [*lines, lines[0]], [*lines[:-1], lines[-1] + ",1"],
                    [*lines[:-1], lines[-1].rsplit(",", 1)[0] + ",-1"]):
            with self.assertRaises(ValueError):
                profiles.compare(rows, bad)
        rows[-1][2][-1] ^= 0x80000000
        report = profiles.compare(rows, lines)
        self.assertEqual(report["status"], "DIVERGED")
        self.assertEqual(report["first_divergence"]["offset"], "0x1b8")
        self.assertEqual(report["first_divergence"]["profile"], 63)
        self.assertEqual(report["first_divergence"]["level"], 2)

    def test_controller_profile_checks_difficulty_words_and_float_bits(self):
        lines = []
        snapshots = {}
        for slot in range(4, 8):
            controller = bytearray(0x23c)
            words = [slot * 100 + i for i in range(16)]
            words[0] = 0x80000000  # -0.0f
            for offset, bits in zip(circuit_launch.PARAMETERS, words, strict=True):
                struct.pack_into("<I", controller, offset, bits)
            snapshots[slot, 1, 0] = (controller, None)
            lines.append(",".join(map(str, ["V", slot, *words])))
        self.assertEqual(circuit_launch.compare_parameters(lines, snapshots, 4)["status"], "PASS")
        for offset in (0x110, 0x144, 0x1ac, 0x1b8):
            controller = snapshots[6, 1, 0][0]
            controller[offset+3] ^= 0x80
            result = circuit_launch.compare_parameters(lines, snapshots, 4)
            self.assertEqual(result["first_divergence"]["field"], f"cpu6.parameter_{offset:x}")
            controller[offset+3] ^= 0x80
        for malformed in (lines[1:], lines[:-1], lines[::-1], [*lines, lines[-1]]):
            with self.assertRaises(ValueError):
                circuit_launch.compare_parameters(malformed, snapshots, 4)

    def test_recorded_commands_keep_computer_row_order_and_initial_update(self):
        inputs = {who: [Namespace(tick=tick, command=rc.Command(
            -0.0, 0.5, who, clear_ack=True, clear_contact=tick == 0))
            for tick in range(-1, 2)] for who in range(4, 8)}
        lines = circuit_launch.replay_commands(inputs, 1, 4).splitlines()
        self.assertEqual(len(lines), 12)
        self.assertEqual(lines[0], "-1 4 -0.0 0.5 4 0")
        self.assertEqual(lines[7], "0 7 -0.0 0.5 7 1")
        self.assertEqual(lines[-1], "1 7 -0.0 0.5 7 0")
        for humans in (0, 3, 5):
            with self.assertRaises(ValueError):
                circuit_launch.replay_commands(inputs, 1, humans)
        with self.assertRaises(ValueError):
            circuit_launch.replay_commands(dict(reversed(inputs.items())), 1, 4)
        inputs[5][1].tick = -1
        with self.assertRaises(ValueError):
            circuit_launch.replay_commands(inputs, 1, 4)

    def test_controller_projection_starts_at_the_first_cpu(self):
        for humans in range(1, 5):
            slots = versus_grid.cpu_rows(humans)
            decisions = [f"C,{tick},{slot}" + ",0"*32 for tick in (-1, 0) for slot in slots]
            decoded = versus_grid.parse_shadow("\n".join(decisions), humans=humans)
            self.assertEqual(list(decoded), [(slot, tick) for tick in (-1, 0) for slot in slots])
            fields = versus_grid.cpu_fields(versus_grid.APPLIED_FIELDS, slots)
            self.assertEqual(len(fields), 3*len(slots))
            self.assertEqual({f.entity for f in fields}, {f"CPU{i}" for i in slots})
            with self.assertRaises(ValueError):
                versus_grid.parse_shadow("\n".join(decisions[1:]), humans=humans)

    def test_sorted_candidates_and_stale_pointers(self):
        state = bytearray(0x23c)
        cars = 0x100000
        records = cars + 0x7e80  # controller 1, first candidate
        struct.pack_into("<I", state, 0x14c, cars)
        struct.pack_into("<I", state, 0x30, cars)
        struct.pack_into("<I", state, 0x4c, cars + 2 * 0xbb8)
        struct.pack_into("<III", state, 0x1bc, 2, records + 28, records)
        self.assertEqual(target_slots_in_order(state, 1), [2, 0])
        for bad in (records, records + 1, records + 56):
            struct.pack_into("<I", state, 0x1c0, bad)
            with self.assertRaises(ValueError):
                target_slots_in_order(state, 1)
        struct.pack_into("<i", state, 0x1bc, 0)
        self.assertEqual(target_slots_in_order(state, 1), [])

    def test_dense_pairs_require_the_last_complete_pass(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "pairs.bin"
            body = bytearray(4 * 0x418)
            # A zero-amount hit still sets the damage timer and cause.
            struct.pack_into("<i", body, 2 * 0x418 + 0xb0c - fc.CAR_START, 40)
            path.write_bytes(b"".join(struct.pack("<4I", 0, i, j, 0) + body
                                      for _ in range(2) for i in range(1, 8) for j in range(i)))
            result = collision_trace_summary(path, dense_end=0)
            self.assertEqual(result["complete_through_tick"], 0)
            self.assertEqual(result["ordered_damage_transitions"][0]["blocked"], 0)
            path.write_bytes(path.read_bytes() * 2)
            self.assertEqual(collision_summaries(path, (0, 0)), [result, result])
            with self.assertRaises(ValueError):
                collision_summaries(path, (0,))
            path.write_bytes(path.read_bytes()[:55*(16 + len(body))])
            with self.assertRaises(ValueError):
                collision_trace_summary(path, dense_end=0)

    def test_rematch_requires_both_finish_streams_and_exact_timer(self):
        rows = [(tick, int(tick >= 2986) + int(tick >= 3058), min(600, 3657 - tick))
                for end in (3656, 960) for tick in range(499, end + 1)]
        data = b"".join(struct.pack("<7I", *row, 0, 0, 0, 1) for row in rows)
        versus_rematch.verify_finish(data, rows)
        for bad in (data[:-1], data[:-28], data + data[-28:]):
            with self.assertRaises(ValueError):
                versus_rematch.verify_finish(bad)
        for bad in (rows[:-1], rows + [rows[-1]], rows[::-1]):
            with self.assertRaises(ValueError):
                versus_rematch.verify_finish(data, bad)
        rows[3058-499] = (3058, 2, 600)
        with self.assertRaises(ValueError):
            versus_rematch.verify_finish(data, rows)
        with self.assertRaises(ValueError):
            versus_rematch.plan("a"*64, "KEY=1:4:0x01\n")

    def test_grid_rematch_rejects_swapped_starts_and_late_finish(self):
        def car(place, extent, off):
            return {0x6f8: 0, 0x700: place - extent, 0x750: 0, 0x758: 1, 0x80c: extent}[off]
        first = Namespace(car=lambda who, off, fmt: car(who, who/8, off))
        places = [2, 5, 7, 6, 3, 4, 1, 0]
        second = Namespace(car=lambda who, off, fmt: car(places[who], who/8, off))
        rematch_grid.verify_grid(first, second)
        places[2], places[3] = places[3], places[2]
        with self.assertRaises(ValueError):
            rematch_grid.verify_grid(first, second)
        rows = [(t, sum(t >= k for k in rematch_grid.FINISHES), min(600, 3597 - t))
                for end in (3596, 960) for t in range(499, end+1)]
        data = b"".join(struct.pack("<7I", *row, 0, 0, 0, 0) for row in rows)
        versus_rematch.verify_finish(data, rows, ends=rematch_grid.ENDS, finishes=rematch_grid.FINISHES)
        rows[3150-499] = (3150, 7, 447)
        with self.assertRaises(ValueError):
            versus_rematch.verify_finish(data, rows, ends=rematch_grid.ENDS, finishes=rematch_grid.FINISHES)

    def test_checkpoint_comparison_checks_every_driver_and_signed_zero(self):
        frames = [None, None, Namespace(car=lambda who, offset, fmt: 0.)]
        row = Sample(0, {f.name: 0. for f in PROBE_FIELDS})
        self.assertEqual(len(row.values), 72)
        self.assertEqual(compare_probes(frames, [row])["status"], "PASS")
        row.values["p7.0x72c"] = -0.
        report = compare_probes(frames, [row])
        self.assertEqual(report["status"], "DIVERGED")
        self.assertEqual(report["first_divergence"]["address"], "car+0x72c")
        with self.assertRaises(ValueError):
            compare_probes(frames, [])

    def test_cosmetic_comparison_checks_signed_timers_and_full_rng(self):
        def car(who, offset, fmt="i"):
            if offset == 0x8f4:
                return -who
            return 0. if fmt == "f" else 0
        frames = [None] + [Namespace(cosmetic=0xffffffff, car=car)] * 3
        values = {f.name: 0. if f.kind == "f32" else 0 for f in EFFECT_FIELDS}
        values.update(cosmetic=0xffffffff, **{f"p{i}.spark_cooldown": -i for i in range(8)})
        rows = [Sample(t, values.copy(), {"debris": []}) for t in (-1, 0, 1)]
        self.assertEqual(compare_effects(frames, rows, {})["status"], "PASS")
        raw = bytearray(256 * PARTICLE.size)
        PARTICLE.pack_into(raw, PARTICLE.size, 1, 0x121000, 20, *([0.] * 12), 1, 1)
        debris = scene_debris(raw)
        self.assertEqual((len(debris), debris[0]["object"], debris[0]["layer"]), (1, 20, 1))
        self.assertEqual(compare_effects(frames, rows, {0: debris})["status"], "DIVERGED")
        rows[1].pools["debris"] = [debris[0] | {"vz": -0.}]
        error = compare_effects(frames, rows, {0: debris})["first_divergence"]
        self.assertEqual((error["tick"], error["address"]), (0, "particle+0x18"))
        rows[1].pools["debris"].clear()
        with self.assertRaises(ValueError):
            scene_debris(raw[:-1])
        rows[2].values["p0.last_lap"] = 5
        error = compare_effects(frames, rows, {})["first_divergence"]
        self.assertEqual((error["tick"], error["address"]), (1, "car+0x9e0"))
        rows[2].values["p0.last_lap"] = 0
        rows[2].values["p2.anchor_y"] = 0.25
        error = compare_effects(frames, rows, {})["first_divergence"]
        self.assertEqual((error["tick"], error["address"]), (1, "car+0xb6c"))
        rows[2].values["p2.anchor_y"] = 0.
        rows[2].values["p7.spark_cooldown"] = 0
        error = compare_effects(frames, rows, {})["first_divergence"]
        self.assertEqual((error["tick"], error["address"]), (1, "car+0x8f4"))
        rows[1].values["cosmetic"] ^= 1
        error = compare_effects(frames, rows, {})["first_divergence"]
        self.assertEqual((error["tick"], error["address"]), (0, "0x470c4c"))
        with self.assertRaises(ValueError):
            compare_effects(frames, rows[:-1], {})

    def test_jump_route_and_repeat(self):
        first, config = versus_jump.build_plan("b"*64)
        second, repeat = versus_jump.build_plan("b"*64, True)
        self.assertEqual(first | {"independent_repeat": True}, second)
        self.assertEqual(config, repeat)
        self.assertEqual((first["course"], first["difficulty"], first["expected_money"]),
                         (9, "hard", 162000))
        self.assertEqual([x for _, x, y in first["route"] if y == 239], [580] + [530]*4)
        self.assertIn("FUN_ORACLE_SEED=18\n", config)
        self.assertNotIn("KEY=", config)

    def test_jump_holds_consume_one_charge_each(self):
        held = [Namespace(tick=t, refresh=t % 4 == 0,
                          command=Namespace(buttons=8, clear_contact=t % 4 == 0))
                for first in (1024, 1680) for t in range(first, first+8)]
        charges = [5]*1026 + [4]*656 + [3]*8
        frames = [Namespace(car=lambda slot, off, *args, i=i: charges[i] if off == 0x978 else .88)
                  for i in range(len(charges))]
        self.assertEqual(versus_jump.verify_jumps(held, frames), [1024, 1680])
        with self.assertRaises(ValueError):
            versus_jump.verify_jumps(held[1:], frames)
        held[4].command.clear_contact = False
        with self.assertRaises(ValueError):
            versus_jump.verify_jumps(held, frames)
        held[4].command.clear_contact = True
        charges[1030] = 3
        with self.assertRaises(ValueError):
            versus_jump.verify_jumps(held, frames)

    def test_effect_frame_requires_every_rgb565_pixel(self):
        header = b"P6\n640 480\n255\n"
        expected = header + b"\xf8\xfc\xf8" * (640 * 480)
        expanded = header + b"\xff" * (640 * 480 * 3)
        compare_effect_frame(600, expected, expanded)
        with self.assertRaisesRegex(ValueError, r"tick 600, \(639, 479\)"):
            compare_effect_frame(600, expected, expanded[:-1] + b"\xf7")
        with self.assertRaisesRegex(ValueError, "invalid native"):
            compare_effect_frame(600, expected, expanded[:-1])
        with self.assertRaisesRegex(ValueError, "invalid original"):
            compare_effect_frame(600, b"", b"")

    def test_grid_seed_and_repeat(self):
        for seed in (0, 25743, 0xffffffff):
            grid = versus_late_grid.Grid(seed)
            first, config = grid.build_plan("a"*64)
            second, repeat = grid.build_plan("a"*64, True)
            self.assertEqual(first | {"independent_repeat": True}, second)
            self.assertEqual(config, repeat)
            self.assertIn(f"FUN_ORACLE_SEED={seed}\n", config)
            self.assertIn("FUN_COLLISION_TRACE=2\n", config)
            self.assertNotIn("KEY=", config)
        for invalid in (-1, 2**32):
            with self.assertRaises(ValueError):
                versus_late_grid.Grid(invalid)
        fx = versus_late_grid.Grid(0xffffffff, effects=True)
        enhanced, config = fx.build_plan("a"*64)
        self.assertEqual(enhanced["schema"], "mcr.versus-late-grid.v3")
        self.assertIn("SCENE_DUMP=1", config)
        self.assertEqual(config, fx.build_plan("a"*64, True)[1])
        self.assertTrue(all(t % 20 == 0 for t in enhanced["effect_ticks"]))
        self.assertNotEqual(fx.run_name(), versus_late_grid.Grid(fx.seed).run_name())
        with self.assertRaises(ValueError):
            versus_late_grid.Grid(0, defaults=True, effects=True)
        defaults, config = versus_late_grid.Grid(0, True).build_plan("a"*64)
        self.assertEqual((defaults["expected_money"], defaults["laps"], defaults["difficulty"]),
                         (10000, 4, "medium"))
        self.assertIn("FUN_ORACLE_SEED=0\n", config)
        self.assertFalse(any(step[2] in (201, 234, 267) for step in defaults["route"]))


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
    def test_two_human_latches_precede_computer_decisions(self):
        frames, source = fixture()
        for frame in frames:
            frame.cars = (frame.cars[0], *frame.cars)
        rows = []
        for original in source[:6] + source[4:]:
            row = original.copy()
            row[0], row[4], row[5] = len(rows), 3, 2
            row[6] = int(len(rows) >= 6) if row[8] == rc.HUMAN else 2
            rows.append(row)
        idle = [(0, 0, 0)] * 5

        def load(p1):
            return rc.decode_grid(b"".join(rc.ROW.pack(*row) for row in rows),
                                  4, frames, idle, players=3, additional_controls=(p1,))

        self.assertEqual(list(load(idle)), [2])
        with self.assertRaisesRegex(ValueError, "P1 poll"):
            load([(0, 1, 0)] * 5)
        rows[6][6] = 0
        with self.assertRaisesRegex(ValueError, "order"):
            load(idle)

    def test_three_car_grid_checks_each_slot_and_process_sequence(self):
        frames, source = fixture()
        for frame in frames:
            frame.cars = (*frame.cars, frame.cars[1])
        rows = []
        for start, end in ((0, 4), (4, 6), (6, 10), (10, 14), (14, 18), (18, 22), (22, 26)):
            for who in ((0,) if start == 4 else (1, 2)):
                for original in source[start:end]:
                    row = original.copy()
                    row[0], row[4], row[6] = len(rows) + 50, 3, who
                    rows.append(row)

        def load(seq=50, controls=None):
            return rc.decode_grid(b"".join(rc.ROW.pack(*row) for row in rows),
                                  4, frames, controls or [(0, 0, 0)]*5,
                                  players=3, sequence_start=seq)
        self.assertEqual(list(load()), [1, 2])
        with self.assertRaisesRegex(ValueError, "order"):
            load(0)
        with self.assertRaisesRegex(ValueError, "P0 poll"):
            load(controls=[(0, 1, 0)]*5)
        for index, word, replacement in ((4, 6, 1), (8, 6, 2), (14, 13, 0), (22, 8, rc.REFRESH)):
            old = rows[index][word]
            rows[index][word] = replacement
            with self.assertRaisesRegex(ValueError, "order"):
                load()
            rows[index][word] = old
        frames[1].draws = 1
        rows[3][14] = 1
        with self.assertRaisesRegex(ValueError, "RNG interval"):
            load()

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
            row = "W,0,1,1,2,0.25,0,100,1,0,0"
            self.assertEqual(compare([header, row]), "PASS")
            self.assertEqual(compare([header, row[:-5] + "0,0,0"]), "DIVERGED")
            self.assertEqual(compare([header, row.replace("W,0,1", "W,0,2")]), "DIVERGED")
            self.assertEqual(compare(["G,0,0"]), "DIVERGED")
            for lines in ([header], [header, row, row], ["G,1,1", row]):
                with self.assertRaises(ValueError):
                    compare(lines)
            cash = struct.pack("<fffh2xiB2xBB7x", 1., 2., .25, 5, 1073741822, 255, 0, 3)
            path.write_bytes(bytes(16) + empty + cash + empty * 598)
            pickup = "W,0,1,1,2,0.25,5,1073741822,255,"
            self.assertEqual(compare([header, pickup + "0,3"]), "PASS")
            self.assertEqual(compare([header, pickup + "1,3"]), "DIVERGED")
            self.assertEqual(compare([header, pickup + "0,4"]), "DIVERGED")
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
