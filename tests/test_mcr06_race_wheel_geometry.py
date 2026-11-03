import struct
import sys
import unittest
from unittest.mock import patch
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "analysis" / "scripts"))

from probe_mcr06_picker_material_visibility import LIVE_VERTEX_RECORD_STRIDE
from probe_mcr06_race_visibility import (
    compare_generated_wheel_suffix,
    average_rgb565_quad,
    average_rgb565_pair,
    decode_rgb565,
    generate_mode1_wheel_source_xyz,
    parse_mode1_header_words,
    search_mode2_screen_alignment,
    score_mode2_pixels_at_placements,
    summarize_mode1_surface,
    summarize_mode2_surface,
    summarize_mode2_destination_surface,
    summarize_live_projected_vertex_fields,
)


def f32_word(value):
    return struct.unpack("<I", struct.pack("<f", value))[0]


class RaceWheelGeometryTest(unittest.TestCase):
    def setUp(self):
        self.header = (
            1,
            1,
            f32_word(0.125),
            f32_word(-0.125),
            f32_word(0.0),
            f32_word(0.25),
            f32_word(0.125),
            f32_word(0.25),
            f32_word(0.0625),
            0,
        )

    def test_generates_four_ordered_groups_of_sixteen_raw_wheel_vertices(self):
        vertices = generate_mode1_wheel_source_xyz(self.header)
        self.assertEqual(len(vertices), 64)
        self.assertEqual(vertices[0], (8, 32, 32))
        self.assertEqual(vertices[1], (-7, 32, 32))
        self.assertEqual(vertices[16][0], 8)
        self.assertEqual(vertices[32][1:], (64, 64))
        self.assertEqual(vertices[48][1:], (64, 64))

    def test_parses_mode1_header_from_bounded_catalog_extent(self):
        payload = struct.pack("<10I", *self.header) + bytes(40)
        dat = b"prefix" + payload + b"suffix"
        catalog = {
            "entries": [{"id": 274, "offset": 6, "length": len(payload)}]
        }
        self.assertEqual(parse_mode1_header_words(dat, catalog, model_row=0), self.header)

    def test_matches_raw_generated_suffix_and_group_markers(self):
        expected = generate_mode1_wheel_source_xyz(self.header)
        source_count = 2
        records = bytearray((source_count + len(expected)) * LIVE_VERTEX_RECORD_STRIDE)
        source_points = ((11, -22, 33), (44, 55, -66))
        for index, point in enumerate(source_points):
            struct.pack_into("<iii", records, index * LIVE_VERTEX_RECORD_STRIDE, *point)
        for index, point in enumerate(expected, start=source_count):
            struct.pack_into("<iii", records, index * LIVE_VERTEX_RECORD_STRIDE, *point)
            struct.pack_into(
                "<h", records, index * LIVE_VERTEX_RECORD_STRIDE + 0x1A,
                (index - source_count) // 16 + 1,
            )
        affine = {
            "status": "affine_match_within_one_unit",
            "best_start_index": 0,
            "linear_transform_target_axis_by_source_axis": [
                [1.0, 0.0, 0.0],
                [0.0, 1.0, 0.0],
                [0.0, 0.0, 1.0],
            ],
            "translation_target_xyz": [0.0, 190.0, 0.0],
        }
        report = compare_generated_wheel_suffix(
            bytes(records), source_count, source_count + 64, expected, affine, (0.0, 0.0)
        )
        self.assertEqual(report["status"], "native_wheel_source_profile_match")
        self.assertEqual(report["exact_vertices"], 64)
        self.assertEqual(report["group_marker_matches"], 64)
        self.assertEqual(report["max_abs_coordinate_error"], 0.0)
        self.assertEqual(
            [wheel["exact_vertices"] for wheel in report["per_wheel"]],
            [16, 16, 16, 16],
        )

    def test_nonzero_runtime_angles_do_not_change_raw_wheel_source_match(self):
        expected = generate_mode1_wheel_source_xyz(self.header)
        records = bytearray(66 * LIVE_VERTEX_RECORD_STRIDE)
        for index, point in enumerate(expected, start=2):
            struct.pack_into("<iii", records, index * LIVE_VERTEX_RECORD_STRIDE, *point)
            struct.pack_into(
                "<h", records, index * LIVE_VERTEX_RECORD_STRIDE + 0x1A,
                (index - 2) // 16 + 1,
            )
        report = compare_generated_wheel_suffix(
            bytes(records),
            2,
            66,
            expected,
            {
                "status": "affine_match_within_one_unit",
                "best_start_index": 0,
                "linear_transform_target_axis_by_source_axis": [
                    [1.0, 0.0, 0.0],
                    [0.0, 1.0, 0.0],
                    [0.0, 0.0, 1.0],
                ],
                "translation_target_xyz": [0.0, 0.0, 0.0],
            },
            (0.1, 0.2),
        )
        self.assertEqual(report["status"], "native_wheel_source_profile_match")
        self.assertEqual(report["runtime_spin_radians"], 0.2)

    def test_projected_vertex_summary_reports_bounded_fixed_point_extents(self):
        records = bytearray(3 * LIVE_VERTEX_RECORD_STRIDE)
        projected = (
            (1 << 16, -(2 << 16), 3 << 16),
            (4 << 16, 5 << 16, -(6 << 16)),
            (7 << 16, 8 << 16, 9 << 16),
        )
        for index, point in enumerate(projected):
            struct.pack_into(
                "<iii", records, index * LIVE_VERTEX_RECORD_STRIDE + 0x0C, *point
            )
        summary = summarize_live_projected_vertex_fields(
            bytes(records), 3, source_vertex_count=2
        )
        self.assertEqual(summary["status"], "summarized")
        self.assertEqual(summary["encoding"], "signed fixed16.16 as established for FUN_00413a60")
        self.assertEqual(summary["source_body"]["q16_16_min_xyz"], [1 << 16, -(2 << 16), -(6 << 16)])
        self.assertEqual(summary["source_body"]["q16_16_max_xyz"], [4 << 16, 5 << 16, 3 << 16])
        self.assertEqual(summary["generated_suffix"]["decoded_min_xyz"], [7.0, 8.0, 9.0])

    def test_mode1_rgb565_pair_resolve_matches_channel_masks(self):
        self.assertEqual(average_rgb565_pair(0xF800, 0x07E0), 0x7BE0)
        self.assertEqual(
            average_rgb565_pair(0x0000, 0x001F, background=0xFFFF),
            average_rgb565_pair(0xFFFF, 0x001F),
        )
        self.assertEqual(decode_rgb565(0xF800), (255, 0, 0))

    def test_mode2_rgb565_quad_resolve_matches_channel_masks_and_zero_underlay(self):
        samples = (0xF800, 0x07E0, 0x001F, 0xFFFF)
        self.assertEqual(average_rgb565_quad(samples), 0x7BEF)
        self.assertEqual(
            average_rgb565_quad((0xF800, 0, 0xF800, 0), background=0x001F),
            average_rgb565_quad((0xF800, 0x001F, 0xF800, 0x001F)),
        )
        with self.assertRaisesRegex(ValueError, "exactly four"):
            average_rgb565_quad((0xF800, 0x07E0, 0x001F))

    def test_mode1_surface_pixel_matches_directdraw_screenshot_rect(self):
        surface = struct.pack("<HH", 0xF800, 0x07E0)
        expected = decode_rgb565(average_rgb565_pair(0xF800, 0x07E0))
        screenshot = Image.new("RGB", (4, 4), (12, 34, 56))
        screenshot.putpixel((1, 1), expected)
        with patch("probe_mcr06_race_visibility.read_remote", return_value=surface):
            report = summarize_mode1_surface(
                123,
                0x20000,
                2,
                1,
                2,
                1,
                1,
                1,
                screenshot,
            )
        self.assertEqual(report["status"], "sampled")
        self.assertEqual(report["mode1_output_rect_xyxy"], [1, 1, 2, 2])
        self.assertEqual(report["screen_comparison"]["compared_pixels"], 1)
        self.assertEqual(report["screen_comparison"]["exact_rgb888_matches"], 1)

    def test_mode2_surface_pixel_matches_directdraw_screenshot_rect(self):
        surface = struct.pack("<4H", 0xF800, 0x07E0, 0x001F, 0xFFFF)
        expected = decode_rgb565(average_rgb565_quad((0xF800, 0x07E0, 0x001F, 0xFFFF)))
        screenshot = Image.new("RGB", (4, 4), (12, 34, 56))
        screenshot.putpixel((1, 1), expected)
        report = summarize_mode2_surface(
            123,
            0x20000,
            2,
            2,
            2,
            1,
            1,
            2,
            screenshot,
            surface,
        )
        self.assertEqual(report["status"], "sampled")
        self.assertEqual(report["mode2_output_rect_xyxy"], [1, 1, 2, 2])
        self.assertEqual(report["screen_comparison"]["compared_pixels"], 1)
        self.assertEqual(report["screen_comparison"]["exact_rgb888_matches"], 1)
        self.assertEqual(
            report["surface_sample_source"], "provided_runtime_sample"
        )

    def test_mode2_surface_excludes_partial_coverage_without_underlay(self):
        surface = struct.pack("<4H", 0xF800, 0, 0xF800, 0)
        screenshot = Image.new("RGB", (2, 2), (12, 34, 56))
        report = summarize_mode2_surface(
            123,
            0x20000,
            2,
            2,
            2,
            0,
            0,
            2,
            screenshot,
            surface,
        )
        comparison = report["screen_comparison"]
        self.assertEqual(comparison["compared_pixels"], 0)
        self.assertEqual(
            comparison["partial_coverage_blocks_excluded_for_unknown_underlay"], 1
        )

    def test_mode2_alignment_search_finds_observed_screen_placement(self):
        predicted = [
            (0, 0, (255, 0, 0)),
            (1, 0, (0, 255, 0)),
            (0, 1, (0, 0, 255)),
            (1, 1, (255, 255, 255)),
        ]
        screenshot = Image.new("RGB", (8, 8), (12, 34, 56))
        for x, y, pixel in predicted:
            screenshot.putpixel((3 + x, 4 + y), pixel)

        result = search_mode2_screen_alignment(
            predicted, screenshot, 2, 2, search_region=(2, 3, 6, 7)
        )

        self.assertEqual(result["candidate_positions_tested"], 9)
        self.assertEqual(
            result["best_candidates"][0]["output_rect_xyxy"], [3, 4, 5, 6]
        )
        self.assertEqual(result["best_candidates"][0]["exact_rgb888_matches"], 4)

    def test_locked_mode2_destination_search_finds_exact_screen_pixels(self):
        words = (0xF800, 0x07E0, 0x1234, 0x001F, 0xFFFF)
        screenshot = Image.new("RGB", (8, 8), (12, 34, 56))
        for (x, y), word in zip(
            ((0, 0), (1, 0), (0, 1), (1, 1)),
            (words[0], words[1], words[3], words[4]),
        ):
            screenshot.putpixel((3 + x, 4 + y), decode_rgb565(word))

        result = summarize_mode2_destination_surface(
            struct.pack("<5H", *words),
            0x20000,
            destination_pitch_pixels=3,
            clipped_width=4,
            surface_height=4,
            screenshot=screenshot,
            search_region=(2, 3, 6, 7),
        )

        best = result["screen_alignment_search"]["best_candidates"][0]
        self.assertEqual(result["status"], "sampled")
        self.assertEqual(best["output_rect_xyxy"], [3, 4, 5, 6])
        self.assertEqual(best["exact_rgb888_matches"], 4)
        self.assertEqual(best["within_one_channel_level_pixels"], 4)

    def test_covered_pixel_score_uses_the_full_target_candidate_positions(self):
        screenshot = Image.new("RGB", (8, 8), (0, 0, 0))
        screenshot.putpixel((5, 5), (255, 0, 0))

        result = score_mode2_pixels_at_placements(
            [(0, 0, (255, 0, 0))],
            screenshot,
            output_width=1,
            output_height=1,
            placements=[{"output_rect_xyxy": [3, 3, 4, 4]}],
        )

        self.assertEqual(
            result["status"], "scored_at_full_target_candidate_placements"
        )
        self.assertEqual(result["candidate_positions_tested"], 1)
        self.assertEqual(
            result["best_candidates"][0]["output_rect_xyxy"], [3, 3, 4, 4]
        )
        self.assertEqual(result["best_candidates"][0]["exact_rgb888_matches"], 0)

    def test_locked_mode2_destination_uses_projected_origin_and_surface_pitch(self):
        pitch = 6
        origin_x, origin_y = 3, 1
        output_words = (0xF800, 0x07E0, 0x001F, 0xFFFF)
        backing = [0] * 17
        for (x, y), word in zip(
            ((0, 0), (1, 0), (0, 1), (1, 1)), output_words
        ):
            backing[(origin_y + y) * pitch + origin_x + x] = word
        screenshot = Image.new("RGB", (8, 8), (12, 34, 56))
        for (x, y), word in zip(
            ((0, 0), (1, 0), (0, 1), (1, 1)), output_words
        ):
            screenshot.putpixel((3 + x, 4 + y), decode_rgb565(word))

        result = summarize_mode2_destination_surface(
            struct.pack("<17H", *backing),
            0x20000,
            destination_pitch_pixels=pitch,
            clipped_width=4,
            surface_height=4,
            screenshot=screenshot,
            search_region=(2, 3, 6, 7),
            destination_origin_x=origin_x,
            destination_origin_y=origin_y,
        )

        best = result["screen_alignment_search"]["best_candidates"][0]
        self.assertEqual(result["status"], "sampled")
        self.assertEqual(result["destination_origin_xy"], [3, 1])
        self.assertEqual(result["required_byte_count"], 34)
        self.assertEqual(best["output_rect_xyxy"], [3, 4, 5, 6])
        self.assertEqual(best["exact_rgb888_matches"], 4)

    def test_locked_mode2_target_alignment_can_exclude_underlay_with_source_coverage(self):
        destination_words = (0x1234, 0xF800)
        source_words = (
            0xFFFF, 0xF800, 0x07E0, 0x0000,
            0xFFFF, 0xF800, 0x0000, 0x0000,
        )
        screenshot = Image.new("RGB", (8, 8), (0, 0, 0))
        screenshot.putpixel((3, 4), decode_rgb565(destination_words[0]))

        result = summarize_mode2_destination_surface(
            struct.pack("<2H", *destination_words),
            0x20000,
            destination_pitch_pixels=2,
            clipped_width=4,
            surface_height=2,
            screenshot=screenshot,
            search_region=(2, 3, 6, 7),
            source_surface_bytes=struct.pack("<8H", *source_words),
            source_surface_width=4,
        )

        coverage = result["covered_source_pixel_alignment_search"]
        best = coverage["best_candidates"][0]
        same_placement = result[
            "covered_source_pixels_at_full_target_placements"
        ]
        full_target_best = result["screen_alignment_search"]["best_candidates"][0]
        self.assertEqual(result["fully_covered_source_pixel_count"], 1)
        self.assertEqual(coverage["fully_covered_pixels_per_candidate"], 1)
        self.assertEqual(best["output_rect_xyxy"], [3, 4, 5, 5])
        self.assertEqual(best["exact_rgb888_matches"], 1)
        self.assertEqual(
            same_placement["best_candidates"][0]["output_rect_xyxy"],
            full_target_best["output_rect_xyxy"],
        )
        self.assertEqual(
            same_placement["status"], "scored_at_full_target_candidate_placements"
        )


if __name__ == "__main__":
    unittest.main()
