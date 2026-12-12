"""Validate captured cosmetic RNG rows before using them as evidence."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'analysis' / 'qa_harness'))
from fun_cosmetic_rng_trace import parse_rows


class CosmeticRngTraceTest(unittest.TestCase):
    def test_valid_and_corrupt_rows(self):
        before = 0xd2f65b55
        after = (before * 214013 + 2531011) & 0xffffffff
        good = struct.pack('<5I', 510, 0x412691, before, after, (after >> 16) & 0x7fff)
        self.assertEqual(parse_rows(good)[0][:2], (510, 0x412691))
        rear = struct.pack('<5I', 504, 0x40f839, before, after, (after >> 16) & 0x7fff)
        self.assertEqual(parse_rows(rear)[0][:2], (504, 0x40f839))
        for bad in (b'', good[:-1], struct.pack('<5I', 510, 0x412691, before, after ^ 1, 0),
                    struct.pack('<5I', 510, 0x123456, before, after, (after >> 16) & 0x7fff)):
            with self.assertRaises(ValueError):
                parse_rows(bad)


if __name__ == '__main__':
    unittest.main()
