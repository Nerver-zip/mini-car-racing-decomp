import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "analysis" / "scripts"))

from verify_mcr06_runtime_mesh_counts import AuditError, audit_runtime_mesh_counts


class RuntimeMeshCountAuditTest(unittest.TestCase):
    def setUp(self):
        self.temp_dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp_dir.cleanup)
        self.run_dir = Path(self.temp_dir.name)
        self.executable_sha256 = "a" * 64
        self.dat_sha256 = "b" * 64
        self.run_dir.joinpath("hash-checks.txt").write_text(
            "\n".join(
                (
                    f"{self.executable_sha256}  post-run repository executable",
                    f"{self.dat_sha256}  post-run repository DAT",
                    f"{self.executable_sha256}  post-run mounted executable",
                    f"{self.dat_sha256}  post-run mounted DAT",
                )
            )
            + "\n",
            encoding="utf-8",
        )
        self.stage_report = {
            "schema_version": 9,
            "reference_executable_sha256": self.executable_sha256,
            "reference_dat_sha256": self.dat_sha256,
            "resources": [],
        }
        variant8_dat_ids = (274, 287, 261, 300, 313, 352, 326, 339)
        self.runtime_probe = {
            "schema": "mcr06-picker-material-visibility-probe.v1",
            "run_dir": str(self.run_dir),
            "canonical_dat_sha256": self.dat_sha256,
            "captures": [],
        }
        for row_index in range(8):
            source_faces = 100 + row_index
            self.stage_report["resources"].append(
                {
                    "model_index": row_index,
                    "variant_index": 8,
                    "dat_id": variant8_dat_ids[row_index],
                    "vertices": 40 + row_index,
                    "faces": source_faces,
                    "wheel_vertex_count": 64,
                    "wheel_face_count": 52,
                    "textures": 8,
                }
            )
            face_table = 0x100000 + row_index * 0x1000
            self.runtime_probe["captures"].append(
                {
                    "expected_row": row_index,
                    "second": 38 + row_index,
                    "renderer_state": {
                        "selected_row": row_index,
                        "face_count": source_faces + 52,
                        "vertex_count": 104 + row_index,
                        "angle_modulo_360": row_index * 45,
                        "face_table": hex(face_table),
                        "face_flags": hex(face_table + (source_faces + 52) * 52),
                        "visibility_mask": "0x6",
                        "descriptor_count": 8,
                        "exact_variant_matches_all_textures": [8],
                    },
                }
            )

    def audit(self):
        return audit_runtime_mesh_counts(
            self.runtime_probe, self.stage_report, "c" * 64, self.dat_sha256
        )

    def add_v6_face_metadata(self):
        for capture, stage_row in zip(
            self.runtime_probe["captures"], self.stage_report["resources"]
        ):
            row_index = capture["expected_row"]
            vertex_table = 0x500000 + row_index * 0x10000
            live_vertex_count = stage_row["vertices"] + 64
            capture["renderer_state"]["vertex_table"] = hex(vertex_table)
            capture["renderer_state"]["descriptor_table"] = hex(
                vertex_table + live_vertex_count * 28
            )
            capture["renderer_state"]["face_metadata_comparison"] = {
                "status": "exact_match",
                "source_resource_id": stage_row["dat_id"],
                "source_face_count": stage_row["faces"],
                "compared_prefix_face_count": stage_row["faces"],
                "live_face_count": stage_row["faces"] + 52,
                "live_face_record_stride_bytes": 52,
                "texture_selector_prefix_exact_match": True,
                "component_group_prefix_exact_match": True,
                "source_texture_selector_sha256": "a" * 64,
                "live_texture_selector_prefix_sha256": "a" * 64,
                "source_component_group_sha256": "b" * 64,
                "live_component_group_prefix_sha256": "b" * 64,
            }

    def test_all_rows_match_source_faces_plus_generated_wheel_faces(self):
        report = self.audit()
        self.assertEqual(report["verified_rows"], 8)
        self.assertEqual(report["wheel_face_count_per_row"], 52)
        self.assertEqual(report["derived_face_record_stride_bytes"], 52)
        self.assertEqual(
            [row["status"] for row in report["rows"]], ["count_consistent"] * 8
        )
        self.assertEqual(report["rows"][0]["observed_live_face_count"], 152)

    def test_rejects_incomplete_runtime_row_coverage(self):
        self.runtime_probe["captures"].pop()
        with self.assertRaisesRegex(AuditError, "eight picker captures"):
            self.audit()

    def test_rejects_wrong_selected_row(self):
        self.runtime_probe["captures"][0]["renderer_state"]["selected_row"] = 1
        with self.assertRaisesRegex(AuditError, "disagrees with the live selected row"):
            self.audit()

    def test_rejects_live_face_count_that_does_not_match_source_plus_wheels(self):
        self.runtime_probe["captures"][0]["renderer_state"]["face_count"] += 1
        with self.assertRaisesRegex(AuditError, "does not equal DAT faces plus wheel faces"):
            self.audit()

    def test_rejects_inconsistent_face_table_spacing(self):
        state = self.runtime_probe["captures"][3]["renderer_state"]
        state["face_flags"] = hex(int(state["face_table"], 16) + state["face_count"] * 48)
        with self.assertRaisesRegex(AuditError, "spacing is inconsistent"):
            self.audit()

    def test_rejects_ambiguous_variant_match(self):
        self.runtime_probe["captures"][0]["renderer_state"][
            "exact_variant_matches_all_textures"
        ] = [0, 8]
        with self.assertRaisesRegex(AuditError, "do not uniquely match variant 8"):
            self.audit()

    def test_rejects_unpinned_or_mismatched_run_hashes(self):
        self.runtime_probe["canonical_dat_sha256"] = "d" * 64
        with self.assertRaisesRegex(AuditError, "different DAT hashes"):
            self.audit()
        self.runtime_probe["canonical_dat_sha256"] = self.dat_sha256
        self.run_dir.joinpath("hash-checks.txt").write_text("", encoding="utf-8")
        with self.assertRaisesRegex(AuditError, "does not match the pinned"):
            self.audit()

    def test_reports_exact_face_metadata_matches_for_v2_probe(self):
        self.runtime_probe["schema"] = "mcr06-picker-material-visibility-probe.v2"
        for capture, stage_row in zip(
            self.runtime_probe["captures"], self.stage_report["resources"]
        ):
            capture["renderer_state"]["face_metadata_comparison"] = {
                "status": "exact_match",
                "source_resource_id": stage_row["dat_id"],
                "source_face_count": stage_row["faces"],
                "compared_prefix_face_count": stage_row["faces"],
                "live_face_count": stage_row["faces"] + 52,
                "live_face_record_stride_bytes": 52,
                "texture_selector_prefix_exact_match": True,
                "component_group_prefix_exact_match": True,
                "source_texture_selector_sha256": "a" * 64,
                "live_texture_selector_prefix_sha256": "a" * 64,
                "source_component_group_sha256": "b" * 64,
                "live_component_group_prefix_sha256": "b" * 64,
            }
        report = self.audit()
        self.assertEqual(report["exact_face_metadata_rows"], 8)
        self.assertEqual(report["mismatched_face_metadata_rows"], 0)
        self.assertEqual(report["rows"][0]["face_metadata_status"], "exact_match")

    def test_v4_and_v5_report_nearest_picker_angle_sample_without_replacing_direct_read(self):
        self.runtime_probe["schema"] = "mcr06-picker-material-visibility-probe.v4"
        for index, (capture, stage_row) in enumerate(
            zip(self.runtime_probe["captures"], self.stage_report["resources"])
        ):
            capture["renderer_state"]["face_metadata_comparison"] = {
                "status": "exact_match",
                "source_resource_id": stage_row["dat_id"],
                "source_face_count": stage_row["faces"],
                "compared_prefix_face_count": stage_row["faces"],
                "live_face_count": stage_row["faces"] + 52,
                "live_face_record_stride_bytes": 52,
                "texture_selector_prefix_exact_match": True,
                "component_group_prefix_exact_match": True,
                "source_texture_selector_sha256": "a" * 64,
                "live_texture_selector_prefix_sha256": "a" * 64,
                "source_component_group_sha256": "b" * 64,
                "live_component_group_prefix_sha256": "b" * 64,
            }
            capture["nearest_runtime_angle_sample_to_screenshot_mtime"] = {
                "selected_row": index,
                "angle_raw_unsigned_degrees": 720 + index,
                "angle_modulo_360": index,
                "sampled_wall_clock_ns": 1_000_000_000 + index,
                "signed_offset_from_screenshot_mtime_ms": -0.25,
            }
        report = self.audit()
        self.assertEqual(report["rows"][3]["runtime_angle_degrees"], 135)
        self.assertEqual(
            report["rows"][3]["angle_nearest_screenshot_mtime_degrees"], 3
        )
        self.assertEqual(
            report["rows"][3]["angle_nearest_screenshot_mtime_offset_ms"], -0.25
        )
        self.runtime_probe["schema"] = "mcr06-picker-material-visibility-probe.v5"
        self.runtime_probe["picker_repeat_captures"] = [
            {
                "second": 42,
                "expected_row": 1,
                "renderer_state": {"selected_row": 1},
            }
        ]
        self.assertEqual(self.audit()["verified_rows"], 8)
        self.runtime_probe["captures"][3][
            "nearest_runtime_angle_sample_to_screenshot_mtime"
        ]["selected_row"] = 4
        with self.assertRaisesRegex(AuditError, "nearest angle sample selected another row"):
            self.audit()

    def test_reports_runtime_metadata_mismatch_without_hiding_count_result(self):
        self.runtime_probe["schema"] = "mcr06-picker-material-visibility-probe.v2"
        for capture, stage_row in zip(
            self.runtime_probe["captures"], self.stage_report["resources"]
        ):
            capture["renderer_state"]["face_metadata_comparison"] = {
                "status": "exact_match",
                "source_resource_id": stage_row["dat_id"],
                "source_face_count": stage_row["faces"],
                "compared_prefix_face_count": stage_row["faces"],
                "live_face_count": stage_row["faces"] + 52,
                "live_face_record_stride_bytes": 52,
                "texture_selector_prefix_exact_match": True,
                "component_group_prefix_exact_match": True,
                "source_texture_selector_sha256": "a" * 64,
                "live_texture_selector_prefix_sha256": "a" * 64,
                "source_component_group_sha256": "b" * 64,
                "live_component_group_prefix_sha256": "b" * 64,
            }
        state = self.runtime_probe["captures"][0]["renderer_state"][
            "face_metadata_comparison"
        ]
        state["status"] = "mismatch"
        state["component_group_prefix_exact_match"] = False
        state["live_component_group_prefix_sha256"] = "c" * 64
        report = self.audit()
        self.assertEqual(report["verified_rows"], 8)
        self.assertEqual(report["mismatched_face_metadata_rows"], 1)

    def test_rejects_exact_metadata_status_with_disagreeing_hashes(self):
        self.runtime_probe["schema"] = "mcr06-picker-material-visibility-probe.v2"
        for capture, stage_row in zip(
            self.runtime_probe["captures"], self.stage_report["resources"]
        ):
            capture["renderer_state"]["face_metadata_comparison"] = {
                "status": "exact_match",
                "source_resource_id": stage_row["dat_id"],
                "source_face_count": stage_row["faces"],
                "compared_prefix_face_count": stage_row["faces"],
                "live_face_count": stage_row["faces"] + 52,
                "live_face_record_stride_bytes": 52,
                "texture_selector_prefix_exact_match": True,
                "component_group_prefix_exact_match": True,
                "source_texture_selector_sha256": "a" * 64,
                "live_texture_selector_prefix_sha256": "d" * 64,
                "source_component_group_sha256": "b" * 64,
                "live_component_group_prefix_sha256": "b" * 64,
            }
        with self.assertRaisesRegex(AuditError, "matching texture-selector hashes disagree"):
            self.audit()

    def test_v6_reports_runtime_source_vertex_matches_and_generated_vertex_counts(self):
        self.runtime_probe["schema"] = "mcr06-picker-material-visibility-probe.v6"
        self.add_v6_face_metadata()
        for index, (capture, stage_row) in enumerate(
            zip(self.runtime_probe["captures"], self.stage_report["resources"])
        ):
            source_hash = f"{index + 1:064x}"
            capture["nearest_runtime_angle_sample_to_screenshot_mtime"] = {
                "selected_row": index,
                "angle_raw_unsigned_degrees": 720 + index,
                "angle_modulo_360": index,
                "sampled_wall_clock_ns": 1_000_000_000 + index,
                "signed_offset_from_screenshot_mtime_ms": 0.5,
            }
            capture["renderer_state"]["vertex_geometry_comparison"] = {
                "status": "exact_match",
                "source_resource_id": stage_row["dat_id"],
                "source_vertex_count": stage_row["vertices"],
                "compared_prefix_vertex_count": stage_row["vertices"],
                "live_vertex_count": stage_row["vertices"] + 64,
                "live_vertex_record_stride_bytes": 28,
                "source_xyz_prefix_exact_match": True,
                "source_xyz_mismatch_count": 0,
                "source_xyz_first_mismatch_indices": [],
                "source_xyz_sha256": source_hash,
                "live_xyz_prefix_sha256": source_hash,
                "additional_live_vertex_count": 64,
            }
        report = self.audit()
        self.assertEqual(report["exact_vertex_geometry_rows"], 8)
        self.assertEqual(report["mismatched_vertex_geometry_rows"], 0)
        self.assertTrue(
            all(row["live_vertex_count_consistent_with_wheel_assembly"] for row in report["rows"])
        )
        self.assertEqual(report["rows"][0]["observed_live_vertex_count"], 104)

    def test_v6_preserves_runtime_vertex_mismatch_as_a_measured_result(self):
        self.runtime_probe["schema"] = "mcr06-picker-material-visibility-probe.v6"
        self.add_v6_face_metadata()
        for index, (capture, stage_row) in enumerate(
            zip(self.runtime_probe["captures"], self.stage_report["resources"])
        ):
            capture["nearest_runtime_angle_sample_to_screenshot_mtime"] = {
                "selected_row": index,
                "angle_raw_unsigned_degrees": 720 + index,
                "angle_modulo_360": index,
                "sampled_wall_clock_ns": 1_000_000_000 + index,
                "signed_offset_from_screenshot_mtime_ms": 0.5,
            }
            capture["renderer_state"]["vertex_geometry_comparison"] = {
                "status": "mismatch" if index == 0 else "unreadable",
                "source_resource_id": stage_row["dat_id"],
                "source_vertex_count": stage_row["vertices"],
                "compared_prefix_vertex_count": stage_row["vertices"],
                "live_vertex_count": stage_row["vertices"] + 64,
                "live_vertex_record_stride_bytes": 28,
                "source_xyz_prefix_exact_match": False,
                "source_xyz_mismatch_count": 1,
                "source_xyz_first_mismatch_indices": [0],
                "source_xyz_sha256": "a" * 64,
                "live_xyz_prefix_sha256": "b" * 64,
                "additional_live_vertex_count": 64,
            }
        report = self.audit()
        self.assertEqual(report["mismatched_vertex_geometry_rows"], 1)
        self.assertEqual(report["unreadable_vertex_geometry_rows"], 7)
        self.assertEqual(report["rows"][0]["vertex_geometry_status"], "mismatch")

    def test_v6_rejects_exact_vertex_match_with_disagreeing_hashes(self):
        self.runtime_probe["schema"] = "mcr06-picker-material-visibility-probe.v6"
        self.add_v6_face_metadata()
        for index, (capture, stage_row) in enumerate(
            zip(self.runtime_probe["captures"], self.stage_report["resources"])
        ):
            capture["nearest_runtime_angle_sample_to_screenshot_mtime"] = {
                "selected_row": index,
                "angle_raw_unsigned_degrees": 720 + index,
                "angle_modulo_360": index,
                "sampled_wall_clock_ns": 1_000_000_000 + index,
                "signed_offset_from_screenshot_mtime_ms": 0.5,
            }
            capture["renderer_state"]["vertex_geometry_comparison"] = {
                "status": "exact_match",
                "source_resource_id": stage_row["dat_id"],
                "source_vertex_count": stage_row["vertices"],
                "compared_prefix_vertex_count": stage_row["vertices"],
                "live_vertex_count": stage_row["vertices"] + 64,
                "live_vertex_record_stride_bytes": 28,
                "source_xyz_prefix_exact_match": True,
                "source_xyz_mismatch_count": 0,
                "source_xyz_first_mismatch_indices": [],
                "source_xyz_sha256": "a" * 64,
                "live_xyz_prefix_sha256": "b" * 64,
                "additional_live_vertex_count": 64,
            }
        with self.assertRaisesRegex(AuditError, "matching source-vertex hashes disagree"):
            self.audit()

    def test_v6_rejects_vertex_table_extent_that_disagrees_with_count_and_stride(self):
        self.runtime_probe["schema"] = "mcr06-picker-material-visibility-probe.v6"
        self.add_v6_face_metadata()
        for index, capture in enumerate(self.runtime_probe["captures"]):
            capture["nearest_runtime_angle_sample_to_screenshot_mtime"] = {
                "selected_row": index,
                "angle_raw_unsigned_degrees": 720 + index,
                "angle_modulo_360": index,
                "sampled_wall_clock_ns": 1_000_000_000 + index,
                "signed_offset_from_screenshot_mtime_ms": 0.5,
            }
            capture["renderer_state"]["vertex_geometry_comparison"] = {
                "status": "unreadable"
            }
        state = self.runtime_probe["captures"][0]["renderer_state"]
        state["descriptor_table"] = hex(int(state["descriptor_table"], 16) + 4)
        with self.assertRaisesRegex(AuditError, "pointer spacing"):
            self.audit()


if __name__ == "__main__":
    unittest.main()
