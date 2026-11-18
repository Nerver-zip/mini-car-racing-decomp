"""Asset-free unit tests for the Original-vs-Native differential QA harness."""

from __future__ import annotations

import pathlib
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from analysis.qa_harness.comparator import (
    compare_and_render_triptych,
    compare_runs,
    read_ppm,
    write_png,
)
from analysis.qa_harness.interactive import wait_for_paused_state, write_step_cmd_atomic
from analysis.qa_harness.native_adapter import NativeTickRecord, _trim_mcrtrace_to_steps
from analysis.qa_harness.scenario import (
    PRESETS,
    build_zeitfahren_clicks,
    resolve_scenario,
    scenario_to_mcrtrace,
    write_shim_config,
)
from analysis.qa_harness.telemetry import (
    QA_FLAG_COUNTDOWN_FROZEN,
    QA_FLAG_ON_GROUND,
    RECORD_SIZE,
    RECORD_STRUCT,
    TELEMETRY_MAGIC,
    TELEMETRY_VERSION,
    QaTelemetryRecord,
    export_csv,
    export_jsonl,
    filter_sim_records,
    load_telemetry_bin,
    mask_to_names,
    names_to_mask,
    telemetry_to_mcrtrace,
)


def make_sample_record(
    *,
    sim_tick_index: int,
    call_seq: int,
    flags: int = QA_FLAG_ON_GROUND,
    pos_x: float = 100.0,
    pos_y: float = 200.0,
    speed: float = 5.0,
    yaw: float = 0.25,
    input_mask: int = 0x05,
    ground_face_idx: int = -1,
    surface_layer: int = -1,
    driver_steer_i8: int = -100,
) -> QaTelemetryRecord:
    return QaTelemetryRecord(
        magic=TELEMETRY_MAGIC,
        version=TELEMETRY_VERSION,
        flags=flags,
        game_tick=call_seq + 10,
        virtual_ms=10000 + call_seq * 8,
        race_type=2,
        countdown_stage=0 if (flags & QA_FLAG_COUNTDOWN_FROZEN) else 3,
        course_id=0,
        participant_count=1,
        rng_state=0x12345678,
        ground_face_idx=ground_face_idx,
        recovery_timer=0,
        inv_hz=120,
        pos_x=pos_x,
        pos_y=pos_y,
        pos_z=1.5,
        vel_x=1.0,
        vel_y=2.0,
        vel_z=0.0,
        planar_vx=1.0,
        planar_vy=2.0,
        fwd_x=0.8,
        fwd_y=0.6,
        fwd_z=0.0,
        yaw=yaw,
        pitch=0.0,
        roll=0.0,
        ground_z=1.0,
        speed=speed,
        visual_steer=-0.1,
        wheel_spin=3.25,
        steer_smoothed=-1.0,
        throttle_smoothed=1.0,
        steer_target=-1.0,
        throttle_target=1.0,
        camera_center=10.0,
        half_extent=2.0,
        driver_buttons=0,
        driver_steer_i8=driver_steer_i8,
        driver_throt_i8=100,
        surface_layer=surface_layer,
        sliding=0,
        grip_state=1,
        grip_prev=1,
        skid_phases=(0, 1, 2, 3),
        input_mask=input_mask,
        reserved0=0,
        camera_x=320,
        camera_y=240,
        sim_tick_index=sim_tick_index,
        call_seq=call_seq,
    )


def make_ppm_bytes(width: int, height: int, rgb: tuple[int, int, int]) -> bytes:
    header = f"P6\n{width} {height}\n255\n".encode("ascii")
    return header + (bytes(rgb) * (width * height))


class QaHarnessTest(unittest.TestCase):
    def test_telemetry_struct_256_bytes_and_signed_roundtrip(self):
        self.assertEqual(RECORD_STRUCT.size, RECORD_SIZE)
        r_frozen = make_sample_record(
            sim_tick_index=0xFFFFFFFF,
            call_seq=0,
            flags=QA_FLAG_COUNTDOWN_FROZEN,
        )
        r0 = make_sample_record(
            sim_tick_index=0,
            call_seq=1,
            ground_face_idx=-1,
            surface_layer=-1,
            driver_steer_i8=-100,
        )
        r1 = make_sample_record(
            sim_tick_index=1,
            call_seq=2,
            input_mask=names_to_mask("up,right"),
            ground_face_idx=42,
            surface_layer=2,
            driver_steer_i8=100,
        )
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = pathlib.Path(tmp)
            bin_path = tmp_path / "telemetry.bin"
            bin_path.write_bytes(r_frozen.pack() + r0.pack() + r1.pack())

            loaded = load_telemetry_bin(bin_path)
            self.assertEqual(len(loaded), 3)
            self.assertTrue(loaded[0].is_countdown_frozen)
            self.assertEqual(loaded[1].ground_face_idx, -1)
            self.assertEqual(loaded[1].surface_layer, -1)
            self.assertEqual(loaded[1].driver_steer_i8, -100)
            self.assertEqual(mask_to_names(loaded[2].input_mask), ["up", "right"])

            sim_only = filter_sim_records(loaded)
            self.assertEqual([r.sim_tick_index for r in sim_only], [0, 1])

            csv_path = tmp_path / "telemetry.csv"
            jsonl_path = tmp_path / "telemetry.jsonl"
            export_csv(sim_only, csv_path)
            export_jsonl(sim_only, jsonl_path)
            self.assertIn("up+left", csv_path.read_text(encoding="utf-8"))
            self.assertIn('"sim_tick_index": 1', jsonl_path.read_text(encoding="utf-8"))

            trace = telemetry_to_mcrtrace(sim_only)
            self.assertIn("MCRTRACE,2,1", trace)
            self.assertIn("STEP,0.0083333333333333332,2", trace)
            self.assertIn("INPUT,0,1,0,1", trace)   # up+left -> steering +1
            self.assertIn("INPUT,1,1,0,-1", trace)  # up+right -> steering -1

    def test_scenario_presets_config_and_clicks(self):
        self.assertIn("left_turn", PRESETS)
        sc = resolve_scenario("left_turn", course=12, model=5)
        with tempfile.TemporaryDirectory() as tmp:
            cfg = pathlib.Path(tmp) / "config.txt"
            write_shim_config(cfg, sc, mode="batch")
            text = cfg.read_text(encoding="utf-8")
            self.assertIn("MODE=batch", text)
            self.assertIn("MAX_SIM_TICKS=360", text)
            self.assertIn("KEY=120:240:0x05", text)

        trace = scenario_to_mcrtrace(sc)
        self.assertIn("STEP,0.0083333333333333332,360", trace)
        trimmed = _trim_mcrtrace_to_steps(trace, 150)
        self.assertIn("STEP,0.0083333333333333332,150", trimmed)
        self.assertIn("INPUT,120,1,0,1", trimmed)
        self.assertNotIn("INPUT,240,", trimmed)

        clicks, start_sec = build_zeitfahren_clicks(course=34, model=7)
        self.assertGreater(start_sec, 130)
        self.assertLessEqual(start_sec, 180)
        self.assertEqual(clicks[-1], (start_sec, 443, 449))

    def test_ppm_png_triptych_and_divergence_report(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = pathlib.Path(tmp)
            orig_dir = tmp_path / "orig_frames"
            nat_dir = tmp_path / "nat_frames"
            out_dir = tmp_path / "cmp"
            orig_dir.mkdir()
            nat_dir.mkdir()

            orig_ppm = orig_dir / "frame_000000.ppm"
            nat_ppm = nat_dir / "native_000001.ppm"
            # Original is 4x3, Native is 4x4 (verifies top-crop alignment to 4x3).
            orig_ppm.write_bytes(make_ppm_bytes(4, 3, (100, 120, 140)))
            nat_ppm.write_bytes(make_ppm_bytes(4, 4, (110, 120, 140)))

            w, h, _ = read_ppm(orig_ppm)
            self.assertEqual((w, h), (4, 3))

            standalone_png = tmp_path / "standalone.png"
            write_png(standalone_png, 2, 2, bytes([255, 0, 0] * 4))
            self.assertTrue(standalone_png.read_bytes().startswith(b"\x89PNG\r\n\x1a\n"))

            triptych = out_dir / "t.png"
            stats = compare_and_render_triptych(orig_ppm, nat_ppm, triptych)
            self.assertEqual((stats["width"], stats["height"]), (4, 3))
            self.assertAlmostEqual(stats["mae_rgb"], 10.0 / 3.0, places=5)
            self.assertAlmostEqual(stats["pct_pixels_maxdiff_gt8"], 100.0, places=3)

            orig_recs = [
                make_sample_record(sim_tick_index=0, call_seq=0, pos_x=50.0, pos_y=60.0, speed=0.0, yaw=0.0),
                make_sample_record(sim_tick_index=1, call_seq=1, pos_x=51.0, pos_y=60.0, speed=2.0, yaw=0.10),
            ]
            nat_recs = [
                NativeTickRecord(1, 0.0, 0.0, 0.0, 0.0, 0.0),
                NativeTickRecord(2, 1.0, 0.0, 0.0, 0.0, 2.0),  # yaw differs at sim_tick=1
            ]
            report = compare_runs(
                orig_recs,
                nat_recs,
                orig_frames_dir=orig_dir,
                native_frames_dir=nat_dir,
                out_dir=out_dir,
                native_mode="mcr09-drive-replay",
            )
            self.assertEqual(report["first_raw_divergence"]["sim_tick"], 0)
            self.assertEqual(report["first_relative_divergence"]["sim_tick"], 1)
            self.assertEqual(report["first_relative_divergence"]["channel"], "rel_yaw_rad")
            self.assertEqual(len(report["image_comparisons"]), 1)
            self.assertTrue((out_dir / "diff_report.md").is_file())
            self.assertTrue((out_dir / "diff_report.json").is_file())

    def test_interactive_atomic_command_and_pause_handshake(self):
        with tempfile.TemporaryDirectory() as tmp:
            qa_io = pathlib.Path(tmp)
            write_step_cmd_atomic(qa_io, seq=3, cmd="STEP", ticks=60, mask=names_to_mask("up,left"))
            cmd_text = (qa_io / "step_cmd.txt").read_text(encoding="utf-8")
            self.assertIn("SEQ=3", cmd_text)
            self.assertIn("TICKS=60", cmd_text)
            self.assertIn("MASK=0x05", cmd_text)

            state_path = qa_io / "step_state.txt"
            state_path.write_text(
                "STATE=PAUSED\nCMD_SEQ=3\nNEXT_SIM_TICK=61\nLAST_SIM_TICK=60\n",
                encoding="utf-8",
            )
            st = wait_for_paused_state(state_path, expected_min_seq=3, timeout_s=2.0)
            self.assertEqual(st["STATE"], "PAUSED")
            self.assertEqual(st["LAST_SIM_TICK"], "60")


if __name__ == "__main__":
    unittest.main()
