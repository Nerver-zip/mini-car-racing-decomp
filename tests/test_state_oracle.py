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
from analysis.qa_harness.scenario import PRESETS, resolve_scenario, summary_dict
from analysis.qa_harness.state_oracle import Field, Sample, compare
from analysis.qa_harness.telemetry import ORACLE_MAGIC, QA_FLAG_COUNTDOWN_FROZEN, QaTelemetryRecord
from analysis.scripts.mcr_qa_harness import main

NATIVE = Path(os.environ.get("MCR_QA_ORACLE", drive.DEFAULT_NATIVE))


def record(i):
    frozen = i < drive.COUNTDOWN
    rec = make_sample_record(call_seq=i, sim_tick_index=0xffffffff if frozen else i-drive.COUNTDOWN,
                             flags=QA_FLAG_COUNTDOWN_FROZEN if frozen else 6,
                             input_mask=0 if frozen else 1)
    return dataclasses.replace(rec, oracle_magic=ORACLE_MAGIC, game_tick=i, face_id=4096,
                               drag=1.0 + 2**-40, spin_remaining=-80000, speed_f64=-0.0)


class OracleTest(unittest.TestCase):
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
            for change in (dict(oracle_magic=0), dict(game_tick=0), dict(input_mask=0),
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
        header = subprocess.check_output([NATIVE, "--header"], text=True).strip().split(",")
        self.assertEqual(header, ["step", *(f.name for f in drive.DRIVE)])
        self.assertEqual(len(list(rng.native_draws(NATIVE, rng.seeds(10)))), 10)
        invalid = subprocess.run([NATIVE, "absent"], input="0 0 8 0\n", text=True, capture_output=True)
        self.assertEqual(invalid.returncode, 2)


if __name__ == "__main__":
    if sys.argv[1:2] == ["--local"]:
        root = Path(os.environ.get("MCR_QA_ORACLE_DIR",
                    REPO_ROOT / "analysis/raw/qa-harness/oracle-v1"))
        name = sys.argv[3]
        target = root / name
        repeat = name == "repeat"
        original = root / "left_turn" if repeat else target
        if not original.exists() or not target.exists() or (not repeat and not drive.DEFAULT_DAT.exists()):
            print(f"SKIP: {name} needs local ORC1 captures and native replay needs the canonical DAT")
            sys.exit(77)
        # Copying a shorter, valid run into another case must never pass CI.
        case = "left_turn" if repeat else name.removesuffix("_s20")
        source = case if case in PRESETS else str(REPO_ROOT / "analysis/qa_harness/scenarios" / f"{case}.json")
        expected = summary_dict(resolve_scenario(source))
        stride = 20 if name.endswith("_s20") else 1
        if (json.loads((original / "manifest.json").read_text())["scenario"] != expected or
                f"RENDER_STRIDE={stride}" not in (original / "qa-io/config.txt").read_text().splitlines()):
            sys.exit(f"INVALID: cached plan or stride differs from {name}")
        args = ["oracle", "--original-run", str(original)]
        args.extend(["--repeat-run", str(target)] if repeat else ["--native", sys.argv[2]])
        sys.exit(main(args))
    unittest.main()
