import hashlib
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "analysis" / "scripts"))

from probe_mcr06_picker_material_visibility import (
    FIRST_DAT_IDS,
    compare_face_metadata_buffers,
    parse_model_face_metadata,
)


def synthetic_mode1_payload():
    header = [0] * 10
    header[0] = 1
    payload = bytearray(struct.pack("<10I", *header))
    payload.extend(struct.pack("<I", 2))
    for selector in (2, 255):
        face = bytearray(32)
        face[28] = selector
        payload.extend(face)
    payload.extend(struct.pack("<I", 1))
    payload.extend(struct.pack("<I", 0x12345678))
    payload.extend(struct.pack("<I", 1))
    payload.extend(struct.pack("<III", 1, 1, 0))
    payload.extend(b"\x09")
    payload.extend(b"\x01\x04")
    return bytes(payload)


class PickerFaceMetadataTest(unittest.TestCase):
    def setUp(self):
        self.payload = synthetic_mode1_payload()
        self.catalog = {
            "entries": [
                {
                    "id": FIRST_DAT_IDS[0] + 8,
                    "offset": 0,
                    "length": len(self.payload),
                }
            ]
        }
        self.source = parse_model_face_metadata(self.payload, self.catalog, 0)

    def live_buffers(self):
        live_face_count = 4
        stride = 52
        records = bytearray(live_face_count * stride)
        for face_index, selector in enumerate((2, 255, 3, 4)):
            records[face_index * stride + 0x2C] = selector
        groups = b"\x01\x04\x02\x03"
        return bytes(records), groups, live_face_count, stride

    def test_parses_face_selectors_and_trailing_groups(self):
        self.assertEqual(self.source["resource_id"], FIRST_DAT_IDS[0] + 8)
        self.assertEqual(self.source["face_count"], 2)
        self.assertEqual(self.source["texture_selectors"], b"\x02\xff")
        self.assertEqual(self.source["component_groups"], b"\x01\x04")

    def test_exact_runtime_prefix_match_reports_hashes_without_raw_bytes(self):
        records, groups, face_count, stride = self.live_buffers()
        result = compare_face_metadata_buffers(
            self.source, records, groups, face_count, stride
        )
        self.assertEqual(result["status"], "exact_match")
        self.assertTrue(result["texture_selector_prefix_exact_match"])
        self.assertTrue(result["component_group_prefix_exact_match"])
        self.assertEqual(
            result["source_texture_selector_sha256"],
            hashlib.sha256(b"\x02\xff").hexdigest(),
        )
        self.assertNotIn("texture_selectors", result)
        self.assertNotIn("component_groups", result)

    def test_selector_and_group_mismatches_are_separately_located(self):
        records, groups, face_count, stride = self.live_buffers()
        records = bytearray(records)
        records[0x2C] = 3
        groups = b"\x00\x04\x02\x03"
        result = compare_face_metadata_buffers(
            self.source, bytes(records), groups, face_count, stride
        )
        self.assertEqual(result["status"], "mismatch")
        self.assertFalse(result["texture_selector_prefix_exact_match"])
        self.assertFalse(result["component_group_prefix_exact_match"])
        self.assertEqual(result["texture_selector_first_mismatch_indices"], [0])
        self.assertEqual(result["component_group_first_mismatch_indices"], [0])

    def test_rejects_short_live_record_buffer(self):
        records, groups, face_count, stride = self.live_buffers()
        with self.assertRaisesRegex(ValueError, "buffer length"):
            compare_face_metadata_buffers(
                self.source, records[:-1], groups, face_count, stride
            )

    def test_rejects_non_per_face_trailing_data(self):
        malformed = self.payload + b"\x00"
        catalog = {
            "entries": [
                {
                    "id": FIRST_DAT_IDS[0] + 8,
                    "offset": 0,
                    "length": len(malformed),
                }
            ]
        }
        with self.assertRaisesRegex(ValueError, "trailing per-face bytes"):
            parse_model_face_metadata(malformed, catalog, 0)


if __name__ == "__main__":
    unittest.main()
