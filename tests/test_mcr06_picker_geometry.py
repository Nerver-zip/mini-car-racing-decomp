import hashlib
import struct
import sys
import tempfile
import threading
import unittest
from collections import deque
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "analysis" / "scripts"))

from probe_mcr06_picker_material_visibility import (
    FIRST_DAT_IDS,
    LIVE_VERTEX_RECORD_STRIDE,
    compare_source_vertices_to_live_buffer,
    parse_model_source_vertices,
    picker_row_capture_schedule,
    parse_capture_request_log,
    nearest_picker_surface_sample,
    read_rgb_screenshot,
    summarize_picker_surface,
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

    def test_picker_schedule_reaches_and_captures_rows_five_through_seven(self):
        schedule = picker_row_capture_schedule((5, 6, 7))

        self.assertEqual(schedule["click_seconds"], [74, 81, 88, 95, 102, 109, 116])
        self.assertEqual(
            schedule["captures"],
            [
                (105, 5, "Multi"),
                (112, 6, "Meloreas"),
                (119, 7, "Hengst"),
            ],
        )
        self.assertEqual(schedule["capture_delay_seconds"], 121)
        self.assertEqual(schedule["timeout_seconds"], 124)

    def test_picker_schedule_rejects_empty_duplicate_and_invalid_rows(self):
        for rows in ((), (2, 2), (-1,), (8,), (True,)):
            with self.subTest(rows=rows), self.assertRaises(ValueError):
                picker_row_capture_schedule(rows)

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

    def test_reads_picker_pixels_only_after_a_stable_decodable_capture(self):
        with tempfile.TemporaryDirectory() as directory:
            screenshot = Path(directory) / "picker.ppm"
            Image.new("RGB", (1024, 768), (12, 34, 56)).save(screenshot)

            decoded = read_rgb_screenshot(screenshot, timeout_seconds=1.0)

        self.assertEqual(decoded.size, (1024, 768))
        self.assertEqual(decoded.getpixel((500, 400)), (12, 34, 56))

    def test_nearest_picker_surface_requires_matching_row_stability_and_tight_time(self):
        lock = threading.Lock()
        samples = deque(
            [
                {
                    "selected_row": 1,
                    "sampled_wall_clock_ns": 960_000_000,
                    "stable_on_immediate_repeat": True,
                    "destination_stable_on_immediate_repeat": False,
                    "destination_bytes": None,
                    "surface_bytes": b"before",
                },
                {
                    "selected_row": 2,
                    "sampled_wall_clock_ns": 1_001_000_000,
                    "stable_on_immediate_repeat": True,
                    "destination_stable_on_immediate_repeat": False,
                    "destination_bytes": None,
                    "surface_bytes": b"wrong row",
                },
                {
                    "selected_row": 1,
                    "sampled_wall_clock_ns": 999_000_000,
                    "stable_on_immediate_repeat": False,
                    "destination_stable_on_immediate_repeat": False,
                    "destination_bytes": None,
                    "surface_bytes": None,
                },
                {
                    "selected_row": 1,
                    "sampled_wall_clock_ns": 1_015_000_000,
                    "stable_on_immediate_repeat": True,
                    "destination_stable_on_immediate_repeat": True,
                    "destination_bytes": b"after target",
                    "surface_bytes": b"after",
                },
            ],
            maxlen=8,
        )

        nearest = nearest_picker_surface_sample(
            samples, lock, 1_000_000_000, expected_row=1
        )
        stale = nearest_picker_surface_sample(
            samples, lock, 2_000_000_000, expected_row=1
        )

        self.assertEqual(nearest["surface_bytes"], b"after")
        self.assertEqual(nearest["sampled_wall_clock_ns"], 1_015_000_000)
        self.assertIsNone(stale)

    def test_nearest_picker_surface_prefers_sample_inside_capture_request(self):
        lock = threading.Lock()
        samples = deque(
            [
                {
                    "selected_row": 2,
                    "sampled_wall_clock_ns": 1_002_000_000,
                    "stable_on_immediate_repeat": True,
                    "destination_stable_on_immediate_repeat": True,
                    "destination_bytes": b"nearest file mtime",
                    "surface_bytes": b"nearest file mtime",
                },
                {
                    "selected_row": 2,
                    "sampled_wall_clock_ns": 970_000_000,
                    "stable_on_immediate_repeat": True,
                    "destination_stable_on_immediate_repeat": True,
                    "destination_bytes": b"inside request",
                    "surface_bytes": b"inside request",
                },
                {
                    "selected_row": 2,
                    "sampled_wall_clock_ns": 962_000_000,
                    "stable_on_immediate_repeat": True,
                    "destination_stable_on_immediate_repeat": True,
                    "destination_bytes": b"near request start",
                    "surface_bytes": b"near request start",
                },
                {
                    "selected_row": 2,
                    "sampled_wall_clock_ns": 978_000_000,
                    "stable_on_immediate_repeat": True,
                    "destination_stable_on_immediate_repeat": True,
                    "destination_bytes": b"near request end",
                    "surface_bytes": b"near request end",
                },
            ],
            maxlen=8,
        )

        selected_start = nearest_picker_surface_sample(
            samples,
            lock,
            screenshot_mtime_ns=1_000_000_000,
            expected_row=2,
            capture_interval_ns=(960_000_000, 980_000_000),
            capture_anchor="start",
        )
        selected_midpoint = nearest_picker_surface_sample(
            samples,
            lock,
            screenshot_mtime_ns=1_000_000_000,
            expected_row=2,
            capture_interval_ns=(960_000_000, 980_000_000),
            capture_anchor="midpoint",
        )
        selected_end = nearest_picker_surface_sample(
            samples,
            lock,
            screenshot_mtime_ns=1_000_000_000,
            expected_row=2,
            capture_interval_ns=(960_000_000, 980_000_000),
            capture_anchor="end",
        )

        self.assertEqual(selected_start["surface_bytes"], b"near request start")
        self.assertEqual(selected_midpoint["surface_bytes"], b"inside request")
        self.assertEqual(selected_end["surface_bytes"], b"near request end")

    def test_capture_request_log_selects_matching_screenshot_and_bounds_times(self):
        with tempfile.TemporaryDirectory() as directory:
            screenshot_a = Path(directory) / "a.png"
            screenshot_b = Path(directory) / "b.png"
            log = (
                f"capture_path={screenshot_a}\n"
                "capture_started_wall_clock_ns=1000000000\n"
                "capture_finished_wall_clock_ns=1005000000\n"
                "capture_status=0\n"
                f"capture_path={screenshot_b}\n"
                "capture_started_wall_clock_ns=2000000000\n"
                "capture_finished_wall_clock_ns=2005000000\n"
                "capture_status=0\n"
            )

            result = parse_capture_request_log(log, screenshot_b)

        self.assertEqual(result["request_started_wall_clock_ns"], 2_000_000_000)
        self.assertEqual(result["request_finished_wall_clock_ns"], 2_005_000_000)
        self.assertEqual(result["request_duration_ms"], 5.0)

    def test_picker_surface_summary_uses_near_time_layout_not_later_live_fields(self):
        with tempfile.TemporaryDirectory() as directory:
            screenshot_path = Path(directory) / "picker.png"
            screenshot = Image.new("RGB", (1024, 768), (12, 34, 56))
            samples = (0xF800, 0x07E0, 0x001F, 0xFFFF)
            pixel = (
                ((0xF800 + 0xF800) >> 2) & 0xF800,
                ((0x07E0 + 0x07E0) >> 2) & 0x07E0,
                ((0x001F + 0x001F) >> 2) & 0x001F,
            )
            packed = pixel[0] | pixel[1] | pixel[2]
            red = (packed >> 11) & 0x1F
            green = (packed >> 5) & 0x3F
            blue = packed & 0x1F
            screenshot.putpixel(
                (1, 1),
                ((red << 3) | (red >> 2), (green << 2) | (green >> 4), (blue << 3) | (blue >> 2)),
            )
            screenshot.save(screenshot_path)

            entry = bytearray(0x2E8)
            struct.pack_into("<I", entry, 0x14C, 0x25000)
            struct.pack_into("<IIII", entry, 0x150, 10, 10, 10, 0)
            struct.pack_into("<ii", entry, 0x144, 50, 50)
            struct.pack_into("<I", entry, 0x174, 2)
            mtime_ns = screenshot_path.stat().st_mtime_ns
            surface_sample = {
                "selected_row": 0,
                "sampled_wall_clock_ns": mtime_ns,
                "renderer_mode": 2,
                "surface_pointer": 0x30000,
                "surface_width": 2,
                "surface_height": 2,
                "clipped_width": 2,
                "origin_x": 1,
                "origin_y": 1,
                "surface_bytes": struct.pack("<4H", *samples),
                "surface_read_duration_ms": 0.1,
                "surface_sha256": "synthetic",
                "destination_pointer": 0x40000,
                "destination_pitch_pixels": 1,
                "destination_bytes": None,
                "destination_stable_on_immediate_repeat": False,
            }

            result = summarize_picker_surface(
                123, bytes(entry), screenshot_path, surface_sample
            )

        self.assertEqual(result["status"], "sampled")
        self.assertEqual(result["surface_pointer"], "0x30000")
        self.assertEqual(result["surface_width"], 2)
        self.assertEqual(result["screen_comparison"]["exact_rgb888_matches"], 1)
        self.assertEqual(
            result["surface_sample_selection"], "nearest_stable_runtime_sample"
        )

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

    def test_finds_source_vertices_after_a_generated_prefix(self):
        live_count = 66
        records = bytearray(live_count * LIVE_VERTEX_RECORD_STRIDE)
        for index in range(64):
            struct.pack_into(
                "<iii", records, index * LIVE_VERTEX_RECORD_STRIDE,
                1000 + index, -1000 - index, 2000 + index,
            )
        for index, coordinates in enumerate(self.source_vertices, start=64):
            struct.pack_into(
                "<iii", records, index * LIVE_VERTEX_RECORD_STRIDE, *coordinates
            )
        result = compare_source_vertices_to_live_buffer(
            self.source,
            bytes(records),
            live_vertex_count=live_count,
            search_all_windows=True,
        )
        self.assertFalse(result["source_xyz_prefix_exact_match"])
        self.assertEqual(
            result["source_xyz_window_search"]["status"], "exact_window_found"
        )
        self.assertEqual(
            result["source_xyz_window_search"]["exact_start_indices"], [64]
        )

    def test_window_search_reports_when_no_exact_source_block_exists(self):
        records = bytearray(self.live_records())
        struct.pack_into("<i", records, LIVE_VERTEX_RECORD_STRIDE + 4, 999)
        result = compare_source_vertices_to_live_buffer(
            self.source,
            bytes(records[: 2 * LIVE_VERTEX_RECORD_STRIDE]),
            live_vertex_count=2,
            search_all_windows=True,
        )
        self.assertEqual(
            result["source_xyz_window_search"]["status"], "no_exact_window"
        )
        self.assertEqual(
            result["source_xyz_window_search"]["best_match_count"], 1
        )

    def test_affine_window_search_finds_rotated_scaled_and_translated_vertices(self):
        source = (
            (0, 0, 0),
            (1, 0, 0),
            (0, 1, 0),
            (0, 0, 1),
            (2, -1, 3),
            (4, 5, 6),
        )
        transformed = tuple(
            (2 * x + 3 * y - z + 17, -x + 4 * y + 2 * z - 9, x - 2 * y + 5 * z + 23)
            for x, y, z in source
        )
        live_count = len(source) + 4
        records = bytearray(live_count * LIVE_VERTEX_RECORD_STRIDE)
        for index in range(4):
            struct.pack_into(
                "<iii", records, index * LIVE_VERTEX_RECORD_STRIDE,
                700 + index, -500 - index, 900 + index,
            )
        for index, coordinates in enumerate(transformed, start=4):
            struct.pack_into(
                "<iii", records, index * LIVE_VERTEX_RECORD_STRIDE, *coordinates
            )
        result = compare_source_vertices_to_live_buffer(
            {
                "resource_id": 274,
                "vertex_count": len(source),
                "source_xyz_records": struct.pack(
                    "<" + "i" * (len(source) * 3),
                    *(coordinate for point in source for coordinate in point),
                ),
            },
            bytes(records),
            live_vertex_count=live_count,
            search_all_windows=True,
        )
        affine = result["source_xyz_affine_window_search"]
        self.assertEqual(affine["best_start_index"], 4)
        self.assertEqual(affine["status"], "affine_match_within_one_unit")
        self.assertLess(affine["rms_coordinate_error"], 1e-8)
        self.assertEqual(
            affine["linear_transform_target_axis_by_source_axis"],
            [[2.0, 3.0, -1.0], [-1.0, 4.0, 2.0], [1.0, -2.0, 5.0]],
        )
        self.assertEqual(affine["translation_target_xyz"], [17.0, -9.0, 23.0])

    def test_translation_window_search_finds_recentered_source_vertices(self):
        live_points = ((-90, 180, -270), (-57, 257, -369))
        records = bytearray(4 * LIVE_VERTEX_RECORD_STRIDE)
        for index, coordinates in enumerate(((700, 800, 900), (701, 801, 901))):
            struct.pack_into(
                "<iii", records, index * LIVE_VERTEX_RECORD_STRIDE, *coordinates
            )
        for index, coordinates in enumerate(live_points, start=2):
            struct.pack_into(
                "<iii", records, index * LIVE_VERTEX_RECORD_STRIDE, *coordinates
            )
        result = compare_source_vertices_to_live_buffer(
            self.source,
            bytes(records),
            live_vertex_count=4,
            search_all_windows=True,
        )
        self.assertEqual(
            result["source_xyz_translation_window_search"]["status"],
            "exact_translation_window_found",
        )
        self.assertEqual(
            result["source_xyz_translation_window_search"]["matching_start_indices"],
            [2],
        )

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
