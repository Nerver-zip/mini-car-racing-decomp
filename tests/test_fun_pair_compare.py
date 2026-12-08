"""Guard against reporting empty differential comparisons as results."""
import sys
import struct
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "analysis" / "qa_harness"))
from fun_pair_compare import COLL_BASE, COLL_ROW, collision_env, compare_players, require_player_rows


class PlayerCoverageTest(unittest.TestCase):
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
            "health", "emp_mask", "emp0", "emp1", "emp2", "emp3", "emp4", "emp5",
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


if __name__ == "__main__":
    unittest.main()
