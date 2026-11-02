import hashlib
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "analysis" / "scripts"))

from probe_mcr06_picker_material_visibility import (
    FIRST_DAT_IDS,
    LIVE_VERTEX_RECORD_STRIDE,
    compare_source_vertices_to_live_buffer,
    parse_model_source_vertices,
)


def synthetic_mode1_payload(vertices):
    header = [0] * 9
    header[0] = 1
    payload = bytearray(struct.pack("<9I", *header))
    payload.extend(struct.pack("<I", len(vertices)))
    for vertex in vertices:
        payload.extend(struct.pack("<iii", *vertex))
    payload.extend(struct.pack("<I", 0))
    return bytes(payload)


class PickerGeometryTest(unittest.TestCase):
    def setUp(self):
        self.source_vertices = ((11, -22, 33), (44, 55, -66))
        self.payload = synthetic_mode1_payload(self.source_vertices)
        self.catalog = {
            "entries": [
                {
                    "id": FIRST_DAT_IDS[0] + 8,
                    "offset": 0,
                    "length": len(self.payload),
                }
            ]
        }
        self.source = parse_model_source_vertices(
            self.payload, self.catalog, model_index=0
        )

    def live_records(self):
        records = bytearray(3 * LIVE_VERTEX_RECORD_STRIDE)
        for index, coordinates in enumerate(self.source_vertices):
            struct.pack_into(
                "<iii", records, index * LIVE_VERTEX_RECORD_STRIDE, *coordinates
            )
            struct.pack_into(
                "<iii", records, index * LIVE_VERTEX_RECORD_STRIDE + 12,
                100 + index, 200 + index, 300 + index,
            )
        return bytes(records)

    def test_parses_only_source_vertex_coordinates_from_mode1_mesh(self):
        self.assertEqual(self.source["resource_id"], FIRST_DAT_IDS[0] + 8)
        self.assertEqual(self.source["vertex_count"], 2)
        self.assertEqual(
            self.source["source_xyz_records"],
            struct.pack("<6i", 11, -22, 33, 44, 55, -66),
        )

    def test_exact_runtime_prefix_match_ignores_transformed_suffix_and_generated_vertices(self):
        result = compare_source_vertices_to_live_buffer(
            self.source, self.live_records(), live_vertex_count=3
        )
        expected_xyz = struct.pack("<6i", 11, -22, 33, 44, 55, -66)
        self.assertEqual(result["status"], "exact_match")
        self.assertTrue(result["source_xyz_prefix_exact_match"])
        self.assertEqual(result["additional_live_vertex_count"], 1)
        self.assertEqual(result["source_xyz_sha256"], hashlib.sha256(expected_xyz).hexdigest())
        self.assertEqual(result["source_xyz_sha256"], result["live_xyz_prefix_sha256"])
        self.assertNotIn("source_xyz_records", result)

    def test_reports_bounded_source_vertex_mismatch_indices(self):
        records = bytearray(self.live_records())
        struct.pack_into("<i", records, LIVE_VERTEX_RECORD_STRIDE + 4, 999)
        result = compare_source_vertices_to_live_buffer(
            self.source, bytes(records), live_vertex_count=3
        )
        self.assertEqual(result["status"], "mismatch")
        self.assertFalse(result["source_xyz_prefix_exact_match"])
        self.assertEqual(result["source_xyz_mismatch_count"], 1)
        self.assertEqual(result["source_xyz_first_mismatch_indices"], [1])

    def test_rejects_truncated_source_vertex_table(self):
        truncated = self.payload[: -4]
        catalog = {
            "entries": [
                {
                    "id": FIRST_DAT_IDS[0] + 8,
                    "offset": 0,
                    "length": len(truncated),
                }
            ]
        }
        with self.assertRaisesRegex(ValueError, "vertex table is truncated"):
            parse_model_source_vertices(truncated, catalog, model_index=0)

    def test_rejects_live_buffer_size_disagreement(self):
        with self.assertRaisesRegex(ValueError, "buffer length"):
            compare_source_vertices_to_live_buffer(
                self.source, self.live_records()[:-1], live_vertex_count=3
            )


if __name__ == "__main__":
    unittest.main()
