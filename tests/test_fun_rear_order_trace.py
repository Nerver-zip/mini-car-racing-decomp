import struct
import unittest

from analysis.qa_harness.fun_rear_order_trace import decode_meta, decode_rows


class RearOrderTraceTest(unittest.TestCase):
    def test_order_and_signed_lifetime(self):
        data = b''.join(struct.pack('<4I3fi', 540, slot, 0, 0, 1.0, 2.0, 0.0, life)
                        for slot, life in ((26, 10), (25, -1)))
        rows = decode_rows(data)
        self.assertEqual([row['slot'] for row in rows], [26, 25])
        self.assertEqual(rows[1]['lifetime'], -1)
        with self.assertRaises(ValueError):
            decode_rows(data[:-1])

    def test_metadata_size_and_values(self):
        self.assertEqual(decode_meta(struct.pack('<2f', 10, 0.125)),
                         {'bucket_half_extent': 10, 'broadphase_expansion': 0.125})
        with self.assertRaises(ValueError):
            decode_meta(b'')


if __name__ == '__main__':
    unittest.main()
