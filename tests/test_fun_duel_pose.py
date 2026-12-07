import struct
import unittest

from analysis.qa_harness.fun_duel_pose import parse_fun_duel_poses


class FunDuelPoseTest(unittest.TestCase):
    def test_interleaved_rows_keep_double_precision_and_signed_values(self):
        raw = (struct.pack('<II5diiiI', 520, 0, 1.25, -2.5, 0.0, 0.0, 1.0, 60, 1, -1, 1) +
               struct.pack('<II5diiiI', 520, 1, 2.25, -1.5, 0.1, -1.0, 0.0, -10, 0, 0, 0))
        first, second = parse_fun_duel_poses(raw)
        self.assertEqual((first.tick, first.participant, first.source), (520, 0, -1))
        self.assertEqual((second.participant, second.health, second.active), (1, -10, 0))
        self.assertEqual((second.x, second.y, second.z), (2.25, -1.5, 0.1))

    def test_rejects_incomplete_or_wrong_participant(self):
        with self.assertRaises(ValueError):
            parse_fun_duel_poses(b'\x00')
        with self.assertRaises(ValueError):
            parse_fun_duel_poses(struct.pack('<II5diiiI', 0, 2, 0, 0, 0, 0, 0, 0, 0, -1, 1))


if __name__ == '__main__':
    unittest.main()
