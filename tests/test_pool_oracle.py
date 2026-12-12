"""Synthetic checks for the slot and bucket projection. No x86 runtime is needed."""
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from analysis.qa_harness import pool_oracle as pool


class PoolTest(unittest.TestCase):
    def test_full_mixed_chains(self):
        data = pool.initial((9, 10, 5, 11, 1, 2)*100)
        rows = pool.snapshot(data)
        self.assertEqual(len(rows), 600)
        self.assertEqual([r["index"] for r in rows if r["bucket"] == 29], list(range(595, -1, -7)))
        for ptr in (0, pool.MANAGER + pool.BASE + 1, pool.MANAGER + pool.BASE + 32*600):
            altered = bytearray(data)
            struct.pack_into("<I", altered, pool.LINKS + 4*29, ptr)
            with self.assertRaises(ValueError):
                pool.snapshot(altered)
        cycle = bytearray(data)
        struct.pack_into("<I", cycle, pool.BASE+28, pool.MANAGER+pool.BASE)
        with self.assertRaisesRegex(ValueError, "chain"):
            pool.snapshot(cycle)

    def test_empty_inactive_and_reordered(self):
        self.assertEqual(pool.snapshot(pool.initial(())), [])
        data = bytearray(pool.initial((11,)))
        struct.pack_into("<i", data, pool.BASE+16, -1)
        with self.assertRaisesRegex(ValueError, "inactive"):
            pool.snapshot(data)
        for invalid in ("8 11 8 0 1 9", "9 0 8 0 1 0", "8 11 8 0 1 601"):
            with self.assertRaises(ValueError):
                next(pool.native_rows(invalid))
        with self.assertRaisesRegex(ValueError, "executable"):
            next(pool.original(b""))


if __name__ == "__main__":
    unittest.main()
