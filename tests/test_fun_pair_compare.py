"""Guard against reporting empty differential comparisons as results."""
import sys
import struct
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "analysis" / "qa_harness"))
from fun_pair_compare import (COLL_BASE, COLL_ROW, REAR_HEAD, REAR_POOL_BYTES,
                              ammo_contact, collision_env, compare_players, compare_rear,
                              compare_shots, compare_special, front_purchase, poll_spans, SPECIAL_ROW, S_COLS,
                              read_orig_rear, require_player_rows)


class PlayerCoverageTest(unittest.TestCase):
    def test_parked_and_scripted_purchases_use_list_cell_and_capacity(self):
        self.assertIsNone(front_purchase("special:2"))
        self.assertEqual(front_purchase("weapon:7"), "5:1")
        self.assertEqual(front_purchase("weapon:8"), "1:1")
        self.assertEqual(front_purchase("weapon:2"), "0:10")
        with self.assertRaises(ValueError):
            front_purchase("weapon:0")

    def test_six_tick_poll_preserves_drive_and_rear_and_excludes_end(self):
        self.assertEqual(list(poll_spans([(500, 506, 0xc1), (510, 516, 64)])),
                         [(500, 506, 0x81), (504, 506, 64), (510, 516, 64)])
        self.assertEqual(list(poll_spans([(500, 504, 64)])), [])

    def test_shots_are_grouped_by_owner_and_check_identity(self):
        homing = dict.fromkeys(S_COLS, 0.0)
        homing.update(owner=0, weapon_id=1)
        swarm = dict(homing, owner=2, weapon_id=5)
        original = {510: {"count": 2, "slots": [swarm, homing]}}
        native = {(510, 0, 0): homing, (510, 2, 0): swarm}
        r = compare_shots(original, native, range(510, 512), 1e-6)
        self.assertIsNone(r["first_field_mismatch"])
        self.assertEqual(r["slots_compared_by_owner"], {0: 1, 2: 1})
        self.assertEqual(r["first_incomplete_tick"], 511)
        native[510, 2, 0] = dict(swarm, weapon_id=1)
        r = compare_shots(original, native, range(510, 511), 1e-6)
        self.assertEqual(r["first_field_mismatch"], (510, "weapon_id", 2))
        del native[510, 2, 0]
        r = compare_shots(original, native, range(510, 511), 1e-6)
        self.assertEqual(r["first_count_mismatch"], (510, 1, 0, 2))

    def test_negative_clock_and_cleared_cause_are_compared(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "special.bin"
            path.write_bytes(SPECIAL_ROW.pack(772, 1, 60, 0, -1, 0, 0, 0, -80))
            row = dict(health=60, score=0, cause=-1, protection=0, recent_ticks=-80)
            native = {(772, 1): row}
            r = compare_special(path, native, range(772, 773), [1])["p1"]
            self.assertTrue(all(v["first_diff_tick"] is None for v in r.values()))
            row.update(cause=0, recent_ticks=39)
            r = compare_special(path, native, range(772, 773), [1])["p1"]
            for name in ("cause", "recent_ticks"):
                self.assertEqual(r[name]["first_diff_tick"], 772)
            with self.assertRaisesRegex(ValueError, "773"):
                compare_special(path, native, range(772, 774), [1])

    def test_ammo_contact_uses_first_live_pickup(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "pool.bin"
            raw = bytearray(REAR_POOL_BYTES)
            for slot, life in enumerate((-1, 0, 1)):
                struct.pack_into("<fffhhi", raw, 32 * slot, slot, 2., 3., 10, 0, life)
            path.write_bytes(raw)
            self.assertEqual(ammo_contact(path, 1), "1:1.0,2.0,3.0")
            path.write_bytes(raw[:-1])
            with self.assertRaises(ValueError):
                ammo_contact(path, 0)

    def test_rear_missing_rows_are_not_empty_pool_observations(self):
        item = (1, 0, 1.0, 2.0, 3.0, 20)
        result = compare_rear({10: [], 11: [item]}, {11: [item], 12: [item]}, range(10, 13), 1e-6)
        self.assertEqual(result['original_ticks_compared'], 2)
        self.assertEqual(result['original_ticks_missing'], 1)
        self.assertEqual(result['first_missing_original_tick'], 12)
        self.assertFalse(result['original_coverage_complete'])
        self.assertIsNone(result['first_set_mismatch'])
        mismatch = compare_rear({10: []}, {10: [item]}, range(10, 11), 1e-6)
        self.assertTrue(mismatch['original_coverage_complete'])
        self.assertEqual(mismatch['first_set_mismatch']['tick'], 10)
        with self.assertRaisesRegex(ValueError, 'no original rear-object rows'):
            compare_rear({}, {}, range(10, 11), 1e-6)

    def test_original_rear_rejects_truncation_and_duplicate_ticks(self):
        row = bytearray(REAR_HEAD.size + REAR_POOL_BYTES)
        struct.pack_into('<I', row, 0, 17)
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'rear.bin'
            for data in (b'', row[:-1], row + row):
                path.write_bytes(data)
                with self.assertRaises(ValueError):
                    read_orig_rear(path)

    def test_collision_flags_follow_both_participants(self):
        row = bytearray(COLL_ROW)
        for index, participant in enumerate((1, 0)):
            offset = 16 + index * 0x418
            struct.pack_into("<i", row, offset + 0xAA4 - COLL_BASE, participant)
            row[offset + 0xB08 - COLL_BASE] = 1 if participant == 1 else 0
        with tempfile.TemporaryDirectory() as tmp:
            qa = Path(tmp)
            later = bytearray(row)
            struct.pack_into("<I", later, 0, 560)
            later[16 + 0xB08 - COLL_BASE] = 0
            (qa / "fun_collision_calls.bin").write_bytes(row + later)
            env = collision_env(qa)
            later_env = collision_env(qa, 560)
            with self.assertRaisesRegex(SystemExit, "tick 561"):
                collision_env(qa, 561)
        self.assertEqual(env["FUN_PAIR_COLLISION_P1"].split(",")[-1], "1")
        self.assertEqual(env["FUN_PAIR_COLLISION_P0"].split(",")[-1], "0")
        self.assertEqual(later_env["FUN_PAIR_COLLISION_P1"].split(",")[-1], "0")

    def test_missing_participant_and_empty_window_are_rejected(self):
        fields = {name: 0 for name in (
            "health", "alive", "score", "cause", "emp_mask", "emp0", "emp1", "emp2", "emp3", "emp4", "emp5",
            "glue", "vx", "vy", "x", "y")}
        original = {(5, 0): fields}
        native = {(5, 0): fields}
        with self.assertRaisesRegex(ValueError, "p1"):
            require_player_rows(compare_players(original, native, range(5, 6)), range(5, 6))
        with self.assertRaisesRegex(ValueError, "p0, p1"):
            require_player_rows(compare_players(original, native, range(6, 6)), range(6, 6))
        original[(5, 1)] = fields
        native[(5, 1)] = fields
        require_player_rows(compare_players(original, native, range(5, 6)), range(5, 6))
        with self.assertRaisesRegex(ValueError, "p0, p1"):
            require_player_rows(compare_players(original, native, range(5, 7)), range(5, 7))


if __name__ == "__main__":
    unittest.main()
