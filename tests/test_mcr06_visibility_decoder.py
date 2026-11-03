#!/usr/bin/env python3
"""Synthetic regression checks for the MCR-06 visibility payload decoder."""
import importlib.util
import pathlib
import struct
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "analysis/scripts/inspect_mcr06_visibility_resources.py"
SPEC = importlib.util.spec_from_file_location("mcr06_visibility_decoder", SCRIPT)
decoder = importlib.util.module_from_spec(SPEC)
sys.modules[SPEC.name] = decoder
SPEC.loader.exec_module(decoder)


def make_payload(
    *,
    codes=(-1, 4),
    span_pointer=0x80,
    span=b"\x1f\xe5\x88",
    tile_bounds=(0, 2, 0, 1),
) -> bytes:
    cell_count = len(codes)
    min_x, max_x, min_y, max_y = tile_bounds
    payload = bytearray(0x1200)
    struct.pack_into(
        "<8I", payload, 0, 0, 0, 0, 0, 0x200, 0x40, cell_count, 0x20
    )
    struct.pack_into("<5I", payload, 0x20, 376, min_x, max_x, min_y, max_y)
    struct.pack_into(f"<{cell_count}b", payload, 0x34, *codes)
    pointers = [span_pointer] + [-1] * (cell_count - 1)
    struct.pack_into(f"<{cell_count}i", payload, 0x40, *pointers)
    if 0 <= span_pointer and span_pointer + len(span) <= len(payload):
        payload[span_pointer : span_pointer + len(span)] = span
    return bytes(payload)


class Mcr06VisibilityDecoderTest(unittest.TestCase):
    def test_decodes_row_major_cells_and_packed_span_fields(self):
        decoded = decoder.parse_visibility_payload(make_payload())
        self.assertEqual(
            (
                decoded.descriptor_word,
                decoded.min_tile_x,
                decoded.max_tile_x,
                decoded.min_tile_y,
                decoded.max_tile_y,
                decoded.row_stride,
                decoded.row_count,
            ),
            (376, 0, 2, 0, 1, 2, 1),
        )
        self.assertEqual([cell.code for cell in decoded.cells], [-1, 4])
        span = decoded.cells[0].spans[0]
        self.assertEqual(
            (span.row, span.start_and_code, span.end_and_final),
            (31, 0xE5, 0x88),
        )
        self.assertEqual(span.run_code, 7)
        self.assertEqual(decoded.cells[1].spans, ())

    def test_negative_span_pointer_becomes_null(self):
        decoded = decoder.parse_visibility_payload(
            make_payload(codes=(-1,), span_pointer=-1, tile_bounds=(4, 5, 8, 9))
        )
        self.assertFalse(decoded.cells[0].span_pointer_present)
        self.assertEqual(decoded.cells[0].spans, ())

    def test_rejects_grid_count_mismatch(self):
        with self.assertRaises(decoder.VisibilityError):
            decoder.parse_visibility_payload(
                make_payload(codes=(-1,), tile_bounds=(0, 2, 0, 1))
            )

    def test_rejects_unterminated_packed_span_list(self):
        with self.assertRaisesRegex(decoder.VisibilityError, "without a terminator"):
            decoder.parse_visibility_payload(
                make_payload(
                    codes=(-1,), span=b"\x01\x21\x08", tile_bounds=(0, 1, 0, 1)
                )
            )

    def test_rejects_packed_span_row_outside_tile(self):
        with self.assertRaisesRegex(decoder.VisibilityError, "outside the 32-row"):
            decoder.parse_visibility_payload(
                make_payload(
                    codes=(-1,), span=b"\x20\x21\x88", tile_bounds=(0, 1, 0, 1)
                )
            )

    def test_rejects_packed_span_pointer_outside_payload(self):
        with self.assertRaisesRegex(decoder.VisibilityError, "payload end"):
            decoder.parse_visibility_payload(
                make_payload(
                    codes=(-1,), span_pointer=0x1200, tile_bounds=(0, 1, 0, 1)
                )
            )

    def test_rejects_payload_without_the_two_tail_tables(self):
        payload = bytearray(make_payload())
        struct.pack_into("<I", payload, 16, 0x1FC)
        with self.assertRaisesRegex(decoder.VisibilityError, "tail tables"):
            decoder.parse_visibility_payload(bytes(payload))


if __name__ == "__main__":
    unittest.main()
