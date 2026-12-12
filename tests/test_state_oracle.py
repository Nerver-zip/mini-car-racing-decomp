"""Synthetic oracle certification. No game data, graphics or Unicorn required."""
from __future__ import annotations

import dataclasses
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

from test_qa_harness import make_sample_record

from analysis.qa_harness import drive_oracle as drive, fun_oracle as fun, rng_oracle as rng
from analysis.qa_harness.build_shim import REPO_ROOT, sha256_file
from analysis.qa_harness import oracle_suite as suite, upgrade_oracle as upgrades
from analysis.qa_harness.state_oracle import Field, Sample, compare
from analysis.qa_harness.telemetry import ORACLE_MAGIC, QA_FLAG_COUNTDOWN_FROZEN, QaTelemetryRecord
from argparse import Namespace

NATIVE = Path(os.environ.get("MCR_QA_ORACLE", drive.DEFAULT_NATIVE))


def record(i):
    frozen = i < drive.COUNTDOWN
    rec = make_sample_record(call_seq=i, sim_tick_index=0xffffffff if frozen else i-drive.COUNTDOWN,
                             flags=QA_FLAG_COUNTDOWN_FROZEN if frozen else 6,
                             input_mask=0 if frozen else 1)
    return dataclasses.replace(rec, oracle_magic=ORACLE_MAGIC, game_tick=i, face_id=4096,
                               drag=1.0 + 2**-40, spin_remaining=-80000, speed_f64=-0.0)


class OracleTest(unittest.TestCase):
    def test_route_extension_is_optional_and_preserves_signed_progress(self):
        raw = record(0).pack()
        self.assertEqual(raw[0x1a4:], bytes(92))
        values = dict(route_magic=drive.ROUTE_MAGIC, signed_lap=-1, checkpoint=4, required=4,
                      lap_ticks=127, crossing_flag=1, segment_index=-1, segment_kind=0)
        packed = dataclasses.replace(record(0), **values).pack()
        self.assertEqual(packed[:0x1a4], raw[:0x1a4])
        self.assertEqual(packed[0x1a4:0x1a8], b"RTE1")
        self.assertEqual(struct.unpack_from("<7i", packed, 0x1a8), (-1, 4, 4, 127, 1, -1, 0))
        decoded = QaTelemetryRecord.unpack(packed)
        self.assertEqual(decoded.pack(), packed)
        expected, = drive.projection([decoded], drive.ROUTE)
        for key in expected.values:
            changed = expected.values.copy()
            changed[key] ^= 1
            result = compare(drive.ROUTE, [expected], [Sample(0, changed)], expected=1, strict=False)
            self.assertEqual(result["first_divergence"]["field"], key)

    def test_layout_and_every_field_mutation(self):
        raw = record(0).pack()
        self.assertEqual(len(raw), 512)
        self.assertEqual(raw[0x150:0x154], b"ORC1")
        self.assertEqual(struct.unpack_from("<d", raw, 0x168)[0], 1.0 + 2**-40)
        self.assertEqual(struct.unpack_from("<ii", raw, 0x19c), (-80000, 4096))
        rec = QaTelemetryRecord.unpack(raw)
        self.assertEqual(rec.pack(), raw)
        rows = list(drive.projection([rec, dataclasses.replace(rec, call_seq=1)], drive.REPEAT))
        self.assertEqual(len(drive.DRIVE), 58)
        for field in drive.REPEAT:
            with self.subTest(field=field.name):
                changed = dict(rows[1].values)
                changed[field.name] += 1
                result = compare(drive.REPEAT, rows, [rows[0], Sample(1, changed)],
                                 strict=False, expected=2)
                self.assertEqual(result["status"], "DIVERGED")
                self.assertEqual(result["matching_prefix"], 1)
                self.assertEqual(result["first_divergence"]["field"], field.name)
                self.assertEqual(result["first_divergence"]["address"], field.address)

    def test_width_signed_zero_and_budget(self):
        def check(a, b, strict=False):
            return compare((Field("x", "x", "car", "f32", 2**-20),),
                           [Sample(0, {"x": a})], [Sample(0, {"x": b})], expected=1, strict=strict)
        self.assertEqual(check(1.0, 1.0+2**-20)["status"], "PASS")
        self.assertEqual(check(1.0, 1.0+2**-19)["status"], "DIVERGED")
        self.assertIsNone(check(1.0, 1.0+2**-40, True)["first_bit_difference"])
        self.assertEqual(check(-0.0, 0.0)["first_bit_difference"]["expected_bits"], "80000000")
        self.assertEqual(check(-0.0, 0.0, True)["status"], "DIVERGED")
        for invalid in [math.nan, math.inf, -math.inf, 1e90, 1]:
            with self.assertRaises(ValueError):
                check(invalid, invalid)
        with self.assertRaises(ValueError):
            Field("x", "x", "car", "u32", 1e-3)

    def test_fail_closed(self):
        row = Sample(0, {"active": 1})
        field = Field("active", "active", "car", "u8")
        for rows in ([], [row, row], [Sample(1, row.values)], [Sample(0, {})],
                     [Sample(0, {"active": 256})], [Sample(0, {"active": True})]):
            with self.assertRaises(ValueError):
                compare((field,), [row], rows, expected=1, strict=False)
        for fields in ((), (field, field)):
            with self.assertRaises(ValueError):
                compare(fields, [row], [row], expected=1, strict=False)

    def test_equal_out_of_range_and_unmatched_slots_are_invalid(self):
        for kind, value in (("u8", 256), ("u32", -1), ("i32", 2**31), ("f32", 1e90), ("f64", math.nan)):
            col = Field("v", "v", "record", kind)
            bad = Sample(0, {"v": value})
            with self.assertRaises(ValueError):
                compare((col,), [bad], [bad], expected=1, strict=True)
            valid = Sample(0, {"x": 1}, {"objects": []})
            for other in ({"v": value}, None):
                extra = Sample(0, valid.values, {"objects": [other]})
                with self.assertRaises(ValueError):
                    compare((Field("x", "x", "header", "i32"),), [valid], [extra], expected=1,
                            strict=False, pools={"objects": (col,)})

    def test_owner_slot_count_and_mask(self):
        slots = struct.pack("<8f8xbBxbxBh", *range(8), 3, 1, -2, 0x88, 37)
        pools = fun.decode_slots(1, 1, slots, 2)
        shot = pools["shots[1]"][0]
        self.assertEqual((shot["layer"], shot["hit_mask"], shot["lifetime"]), (-2, 136, 37))
        def check(candidate):
            return compare((Field("p", "p", "car", "u8"),), [Sample(510, {"p": 1}, pools)],
                           [Sample(510, {"p": 1}, candidate)], expected=1, start=510,
                           strict=False, pools={k: fun.SHOT for k in pools})["first_divergence"]
        self.assertIsNone(check(pools))
        first = check({**pools, "shots[1]": [dict(shot, hit_mask=0)]})
        self.assertEqual((first["tick"], first["entity"], first["field"]),
                         (510, "shots[1][0]", "hit_mask"))
        self.assertEqual(check({**pools, "shots[1]": []})["field"], "shots[1].count")
        with self.assertRaises(ValueError):
            check({})
        with self.assertRaises(ValueError):
            fun.decode_slots(9, 8, slots, 2)

    def test_provenance_and_independent_repeat(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            io = root / "qa-io"
            io.mkdir()
            stream = io / "telemetry.bin"
            config = io / "config.txt"
            config.write_text("MODE=batch\nMAX_SIM_TICKS=1\nRENDER_STRIDE=1\nKEY=0:2:0x01\n")
            (io / "shim.log").write_text("verified QA hooks on canonical AsphaltDuell.exe\n"
                                         "QA session finished cleanly\n")
            (root / "runner_stdout.log").write_text(
                f"{drive.EXE_SHA}  mounted executable\n{drive.DAT_SHA}  mounted DAT\n"
                "Evidence directory: /tmp/synthetic\nWine entrypoint process exit status: 0\n")
            plan = dict(name="example", max_sim_ticks=1, model=2, course=0, variant=8,
                        allow_false_start=False, spans=[dict(start_tick=0, end_tick=2,
                                                            keys=["up"], mask_hex="0x01")])
            manifest = dict(exe_sha256=drive.EXE_SHA, dat_sha256=drive.DAT_SHA,
                            shim_sha256="a"*64, telemetry_semantics=4, scenario=plan,
                            run_status=dict(outcome="valid_drive"), config_sha256=sha256_file(config),
                            countdown_records=360, sim_records=1, total_records=361)
            prefix = b"".join(record(i).pack() for i in range(360))
            def publish(last):
                stream.write_bytes(prefix + last.pack())
                manifest["telemetry_sha256"] = sha256_file(stream)
                (root / "manifest.json").write_text(json.dumps(manifest))
            publish(record(360))
            self.assertEqual(len(drive.load_capture(root).records), 361)
            with self.assertRaisesRegex(ValueError, "distinct"):
                drive.check_drive(root, NATIVE, drive.DEFAULT_DAT, False, root)
            stream.write_bytes(prefix)
            with self.assertRaisesRegex(ValueError, "truncated"):
                drive.load_capture(root)
            for change in (dict(oracle_magic=0), dict(route_magic=drive.ROUTE_MAGIC), dict(game_tick=0), dict(input_mask=0),
                           dict(participant_count=2), dict(course_id=3)):
                publish(dataclasses.replace(record(360), **change))
                with self.assertRaisesRegex(ValueError, "checkpoint"):
                    drive.load_capture(root)
            manifest["exe_sha256"] = "0"*64
            publish(record(360))
            with self.assertRaisesRegex(ValueError, "canonical"):
                drive.load_capture(root)

    def test_prepared_pair_end_to_end(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            io = root / "qa-io"
            io.mkdir()
            players = b"".join(struct.pack("<IIiii9I4d", 499, who, 80, 0, -1,
                                           *([0]*8), 1, 0, 0, 0, 0) for who in range(2))
            (io / "fun_duel_emp.bin").write_bytes(players)
            (io / "fun_refill.bin").write_bytes(struct.pack("<I8xI44x", 499, 2))
            (io / "fun_proj_state.bin").write_bytes(struct.pack("<III460x", 499, 0, 0))
            manifest = dict(run="test", drivers=2, special_trace=False, rear_trace=False,
                            exe_sha256=drive.EXE_SHA, dat_sha256=drive.DAT_SHA, runner_exit=0,
                            hooks_verified=True, profile_restored=True, status="captured",
                            prepared_pose=dict(tick=499), end_tick=500,
                            outputs={p.name: dict(sha256=sha256_file(p)) for p in io.iterdir()})
            (root / "manifest.json").write_text(json.dumps(manifest))
            (root / "pair_compare.json").write_text(json.dumps(dict(run="test")))
            def export(health):
                rows = ["kind,tick,id"]
                for who in range(2):
                    p = [0]*30
                    p[:5] = ["p", 499, who, 1, health if who else 80]
                    p[17], p[26] = 2, -1
                    rows.append(",".join(map(str, p)))
                (root / "native_pair_replay.csv").write_text("\n".join(rows))
            export(80)
            self.assertEqual(fun.check_pair(root, 499, False)["status"], "PASS")
            with self.assertRaisesRegex(ValueError, "missing projectiles at tick 500"):
                fun.check_pair(root, None, False)
            export(79)
            failure = fun.check_pair(root, 499, False)["first_divergence"]
            self.assertEqual((failure["entity"], failure["field"]), ("vehicle[1]", "p1.health"))
            (io / "fun_refill.bin").write_bytes(b"")
            with self.assertRaisesRegex(ValueError, "changed fun_refill"):
                fun.check_pair(root, 499, False)

    def test_upgrade_boundaries(self):
        with self.assertRaisesRegex(ValueError, "hash"):
            next(upgrades.original(b"other"))
        self.assertEqual(len(set(upgrades.CASES)), 8*6**3)
        self.assertEqual(upgrades.CASES[-1], (7, 5, 5, 5))
        with self.assertRaisesRegex(ValueError, "reordered"):
            next(upgrades.native_rows("0 0 1 0 0 0 0 0 0 0"))

    def test_rng_pin_and_cases(self):
        with self.assertRaisesRegex(ValueError, "hash"):
            next(rng.original_draws(b"wrong", [0]))
        self.assertEqual(rng.seeds(5), [0, 1, 0x7fffffff, 0x80000000, 0xffffffff])
        self.assertEqual(rng.seeds(100), rng.seeds(100))
        self.assertEqual(len(set(rng.seeds(65536))), 65536)
        with self.assertRaises(ValueError):
            rng.seeds(65537)

    @unittest.skipUnless("MCR_QA_ORACLE" in os.environ or NATIVE.is_file(), "build mcr_state_oracle")
    def test_native_contract(self):
        rows = list(upgrades.native_rows(subprocess.check_output([NATIVE, "--upgrades"], text=True)))
        self.assertEqual(len(rows), len(upgrades.CASES))
        for i, row in enumerate(rows):
            m, e, t, a = upgrades.CASES[i]
            self.assertEqual(row.values["threshold"], row.values["acceleration"])
            self.assertEqual(row.values["health"], rows[m*216].values["health"]+20*a)
            if t:
                self.assertGreater(row.values["acceleration"], rows[i-6].values["acceleration"])
            if e:
                self.assertGreater(row.values["power"], rows[i-36].values["power"])
        header = subprocess.check_output([NATIVE, "--header"], text=True).strip().split(",")
        self.assertEqual(header, ["step", *(f.name for f in drive.DRIVE)])
        extended = subprocess.check_output([NATIVE, "--header", "--route"], text=True)
        self.assertEqual(extended.strip().split(","), header + [f.name for f in drive.ROUTE])
        self.assertEqual(len(list(rng.native_draws(NATIVE, rng.seeds(10)))), 10)
        invalid = subprocess.run([NATIVE, "absent"], input="0 0 8 0\n", text=True, capture_output=True)
        self.assertEqual(invalid.returncode, 2)


if __name__ == "__main__":
    if sys.argv[1:2] == ["--local"]:
        controls = Path(os.environ.get("MCR_QA_ORACLE_DIR", suite.ROOT / "oracle-v1"))
        name = sys.argv[3]
        args = Namespace(root=suite.ROOT, build=Path(sys.argv[2]).parent)
        root = args.root / "readiness"
        if name in suite.VERSUS or name == "repeat-computer-lap":
            paths = [root / ("versus-2" if name == "commands-versus" else "versus-lap")]
            if name == "repeat-computer-lap":
                paths.append(root / "versus-lap-repeat")
        elif name in suite.KEEP:
            paths = [root / "keep-a"]
            if name in suite.REPEATS:
                paths.append(root / "keep-b")
        elif name == suite.ROUTE_REPEAT:
            base = name.removeprefix("repeat-")
            paths = [root / base, root / (base + "_repeat")]
        elif name == "repeat":
            paths = [controls / "left_turn", controls / "repeat"]
        else:
            paths = [(controls if name in suite.CONTROLS else root) / name]
        if name not in (*suite.REPEATS, "commands-versus"):
            paths.append(drive.DEFAULT_DAT)
        if not all(path.exists() for path in paths):
            print(f"SKIP: {name} needs a local capture or the canonical DAT")
            sys.exit(77)
        result = (suite.evaluate(name, args) if name in (*suite.VERSUS, *suite.KEEP, "repeat-computer-lap")
                  else suite.drive_case(name, args, controls))
        print(name, result["status"], result.get("first_divergence"))
        sys.exit(int(result["status"] != "PASS"))
    unittest.main()
