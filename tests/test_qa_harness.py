"""Asset-free unit tests for the Original-vs-Native differential QA harness."""

from __future__ import annotations

import dataclasses
import math
import pathlib
import stat
import struct
import subprocess
import sys
import tempfile
import os
import types
import unittest
import unittest.mock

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
from analysis.qa_harness.native_adapter import (
    NativeTickRecord,
    _trim_mcrtrace_to_steps,
    load_native_diagnostic_csv_with_schema,
    probe_native_capabilities,
    run_native_replay,
)
from analysis.qa_harness.scenario import (
    PRESETS,
    build_zeitfahren_clicks,
    resolve_scenario,
    scenario_to_mcrtrace,
    scenario_to_original_replay,
    write_shim_config,
)
from analysis.qa_harness.telemetry import (
    QA_FLAG_ACTIVE_CAR,
    QA_FLAG_COUNTDOWN_FROZEN,
    QA_FLAG_FALSE_START,
    QA_FLAG_ON_GROUND,
    RECORD_SIZE,
    RECORD_SIZE_V2,
    RECORD_STRUCT,
    RECORD_STRUCT_V2,
    TELEMETRY_MAGIC,
    TELEMETRY_VERSION,
    QaTelemetryRecord,
    classify_original_run,
    compute_original_initial_state_and_digest,
    export_csv,
    export_jsonl,
    filter_sim_records,
    load_telemetry_bin,
    mask_to_names,
    mask_to_original_input,
    mask_to_vehicle_input,
    mcrtrace_to_original_replay,
    names_to_mask,
    original_replay_to_mcrtrace,
    resolve_vehicle_resource_id,
    telemetry_to_mcrtrace,
    telemetry_to_original_replay,
)


def make_sample_record(
    *,
    sim_tick_index: int,
    call_seq: int,
    flags: int = QA_FLAG_ON_GROUND | QA_FLAG_ACTIVE_CAR,
    countdown_stage: int | None = None,
    pos_x: float = 100.0,
    pos_y: float = 200.0,
    speed: float = 5.0,
    yaw: float = 0.25,
    input_mask: int = 0x05,
    ground_face_idx: int = -1,
    surface_layer: int = -1,
    driver_steer_i8: int = -100,
) -> QaTelemetryRecord:
    cd = (
        countdown_stage
        if countdown_stage is not None
        else (0 if (flags & QA_FLAG_COUNTDOWN_FROZEN) else 3)
    )
    return QaTelemetryRecord(
        magic=TELEMETRY_MAGIC,
        version=TELEMETRY_VERSION,
        flags=flags,
        game_tick=call_seq + 10,
        virtual_ms=10000 + call_seq * 8,
        race_type=1,
        countdown_stage=cd,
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


def make_synthetic_dat_bytes() -> bytes:
    """Build a minimal valid DAT containing course 0 slot 1 and vehicle 261 mesh."""
    # Course 0: 11-word header + 64-entry pointer table (table_end >= 0xf8) + start_grid (0x104 bytes)
    ptr_cnt = 64
    course_hdr = struct.pack("<11I", *([0] * 5), 11 * 4, ptr_cnt, 0, 0, 0, 0)
    ptr_tbl = bytes(ptr_cnt * 4)
    table_end = 11 * 4 + ptr_cnt * 4
    # rel moves geom_base from (table_end - 0xf8) -> (table_end + 8)
    rel = (table_end + 8) - (table_end - 0xF8)
    start_block = bytearray(0x104)
    # Slot 1 at offset 12: (-0.021, -2.35, 0.0), yaw at 0xc4: 1.57079637
    struct.pack_into("<fff", start_block, 12, -0.021, -2.35, 0.0)
    struct.pack_into("<f", start_block, 0xC4, math.pi / 2.0)
    course_payload = course_hdr + ptr_tbl + struct.pack("<Ii", 0, rel) + bytes(start_block)

    # Vehicle 261 (model 2 variant 8): mode=1, header[2..3]=(0.0, 0.0), vertex_count=2
    veh_hdr = struct.pack("<10I", 1, 0, 0, 0, 0, 0, 0, 0, 0, 2)
    veh_verts = struct.pack("<iii", 0, -550, 0) + struct.pack("<iii", 0, 550, 0)
    veh_payload = veh_hdr + veh_verts

    index_size = 425 * 8
    c0_off = index_size
    v261_off = c0_off + len(course_payload)
    buf = bytearray(v261_off + len(veh_payload))
    struct.pack_into("<II", buf, 0 * 8, c0_off, len(course_payload))
    struct.pack_into("<II", buf, 261 * 8, v261_off, len(veh_payload))
    buf[c0_off : c0_off + len(course_payload)] = course_payload
    buf[v261_off : v261_off + len(veh_payload)] = veh_payload
    return bytes(buf)


class QaHarnessTest(unittest.TestCase):
    def test_missing_fullframe_captures_skip_without_image_packages(self):
        script = ROOT / "analysis/qa_harness/fun_fullframe_compare.py"
        with tempfile.TemporaryDirectory() as empty:
            result = subprocess.run(
                [sys.executable, "-I", "-S", str(script), "--check", "--no-images",
                 "--original", empty, "--native-p0", empty, "--native-p1", empty],
                capture_output=True, text=True, check=False,
            )
        self.assertEqual(result.returncode, 77, result.stderr)
        self.assertIn("local capture missing", result.stdout)

    def test_front_purchase_validation_uses_snapshot_slot_zero(self):
        from analysis.qa_harness.fun_pair_compare import verify_purchased_front

        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory) / "fun_launch_car.bin"
            data = bytearray(0x520)
            struct.pack_into("<iIII", data, 0x910 - 0x560, 6, 1, 1, 0)
            path.write_bytes(data)
            self.assertEqual(verify_purchased_front(path, 6),
                             {"tick": 504, "id": 6, "factor": 1, "multiplier": 1, "ammo": 0})
            with self.assertRaisesRegex(ValueError, "front purchase mismatch"):
                verify_purchased_front(path, 4)
            path.write_bytes(bytes(10))
            with self.assertRaisesRegex(ValueError, "truncated"):
                verify_purchased_front(path, 6)

    def test_armor_purchase_validation_requires_original_installation(self):
        from analysis.qa_harness.fun_pair_compare import verify_purchased_armor

        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory) / "fun_duel_special.bin"
            path.write_bytes(struct.pack("<9I", 480, 1, 80, 0, 0, 0, 1, 1, 0))
            self.assertEqual(verify_purchased_armor(path, 1),
                             {"tick": 480, "installed": 1, "protection": 1})
            with self.assertRaisesRegex(ValueError, "no participant"):
                verify_purchased_armor(path, 0)
            path.write_bytes(struct.pack("<9I", 480, 1, 80, 0, 0, 0, 0, 0, 0))
            with self.assertRaisesRegex(ValueError, "purchase mismatch"):
                verify_purchased_armor(path, 1)
            path.write_bytes(path.read_bytes()[:-1])
            with self.assertRaisesRegex(ValueError, "truncated"):
                verify_purchased_armor(path, 1)

    def test_rear_purchase_validation_rejects_failed_and_truncated_capture(self):
        from analysis.qa_harness.fun_pair_compare import verify_purchased_rear

        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory) / "fun_rear_objects.bin"
            pool = bytes(600 * 32)
            path.write_bytes(struct.pack("<4I", 500, 3, 1, 0) + pool)
            self.assertEqual(verify_purchased_rear(path, 3, 500),
                             {"tick": 500, "id": 3, "ammo": 1})
            with self.assertRaisesRegex(ValueError, "rear purchase mismatch"):
                verify_purchased_rear(path, 0, 500)
            with self.assertRaisesRegex(ValueError, "no row"):
                verify_purchased_rear(path, 3, 501)
            path.write_bytes(path.read_bytes()[:-1])
            with self.assertRaisesRegex(ValueError, "truncated"):
                verify_purchased_rear(path, 3, 500)

    def test_drive_compare_rejects_missing_and_nonfinite_native_rows(self):
        from analysis.qa_harness import fun_drive_compare as drive

        record = types.SimpleNamespace(game_tick=0, pos_x=0.0, pos_y=0.0, pos_z=0.0,
                                       yaw=0.0, fwd_x=1.0, fwd_y=0.0, half_extent=0.1,
                                       planar_vx=0.0, planar_vy=0.0, vel_z=0.0,
                                       current_health=60)
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            (root / "manifest.json").write_text('{"p0_keys": ["0:1:0x01"]}')
            argv = ["fun_drive_compare.py", str(root), "--native-bin", "dummy"]
            with unittest.mock.patch.object(sys, "argv", argv), \
                 unittest.mock.patch.object(drive, "load_telemetry_bin", return_value=[]), \
                 unittest.mock.patch.object(drive, "filter_sim_records", return_value=[record]), \
                 unittest.mock.patch.object(drive.subprocess, "run") as run:
                run.return_value = types.SimpleNamespace(stdout="")
                with self.assertRaisesRegex(ValueError, "missing participant 0"):
                    drive.main()
                row = ["0"] * 26
                row[0], row[2], row[4], row[13] = "p", "0", "60", "nan"
                run.return_value = types.SimpleNamespace(stdout=",".join(row))
                with self.assertRaisesRegex(ValueError, "non-finite x"):
                    drive.main()
                (root / "qa-io").mkdir()
                original = [0] * 29
                original[28] = 2
                (root / "qa-io" / "fun_extra.bin").write_bytes(struct.pack("<29I", *original))
                row[13] = "0"
                run.return_value = types.SimpleNamespace(stdout=",".join(row[:25]))
                with self.assertRaisesRegex(ValueError, "missing contact state"):
                    drive.main()

    def test_extra_trace_reads_ground_contact_words(self):
        from analysis.qa_harness.fun_drive_compare import read_ground_contact

        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory) / "fun_extra.bin"
            self.assertEqual(read_ground_contact(path), {})
            rows = []
            for tick, contact in ((498, 2), (505, 0), (574, 1)):
                row = [0] * 29
                row[0], row[28] = tick, contact
                rows.append(struct.pack("<29I", *row))
            path.write_bytes(b"".join(rows))
            self.assertEqual(read_ground_contact(path), {498: 2, 505: 0, 574: 1})
            path.write_bytes(b"".join(rows) + b"\x00")
            with self.assertRaises(struct.error):
                read_ground_contact(path)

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

    def test_telemetry_v2_record_roundtrip_and_v1_backcompat(self):
        # qa_telemetry.h grew to a 512-byte v2 record whose trailing channels
        # stream the driver movement/slope inputs (car+0x8ac/0x8b0/...); the
        # 256-byte v1 prefix is byte-identical and v1 captures parse unchanged.
        self.assertEqual(RECORD_STRUCT_V2.size, RECORD_SIZE_V2)
        self.assertEqual(RECORD_STRUCT.size, RECORD_SIZE)
        base = make_sample_record(sim_tick_index=823, call_seq=1183)
        v2 = dataclasses.replace(
            base,
            version=2,
            slope_magnitude=0.29208162,
            slope_azimuth=0.0,
            gravity_factor=0.6,
            mass_factor=5.0,
            base_accel_f=8.744562,
            lat_threshold_f=8.744562,
            k_drag_f=-1.0842021724855044e-19,
            k_roll_f=2.0,
            top_speed_f=46420.4453125,
            steer_sens_f=12.0,
            nominal_f=3.3582966,
            dt_scale_f=1.0,
            mini_push_amp=0.0,
            slip_ratio_f=0.0,
            lat_accel_f=-7.042,
            wall_drag_timer=0.0,
            surface_index=0,
            mini_push_counter=0,
            skid_mode=-1,
            skid_counter=0,
        )
        blob = v2.pack()
        self.assertEqual(len(blob), RECORD_SIZE_V2)
        loaded = QaTelemetryRecord.unpack(blob)
        self.assertEqual(loaded.version, 2)
        self.assertAlmostEqual(loaded.slope_magnitude, 0.29208162, places=7)
        self.assertAlmostEqual(loaded.lat_accel_f, -7.042, places=4)
        self.assertEqual(loaded.skid_mode, -1)
        # The v1 prefix layout is preserved bit-for-bit; only the version word
        # differs (the loader dispatches on it).
        v1_prefix = dataclasses.replace(base, version=1).pack()
        self.assertEqual(blob[:4], v1_prefix[:4])  # magic
        self.assertEqual(blob[6:RECORD_SIZE], v1_prefix[6:RECORD_SIZE])

        v1 = dataclasses.replace(base, version=1)
        self.assertEqual(len(v1.pack()), RECORD_SIZE)
        v1_loaded = QaTelemetryRecord.unpack(v1.pack())
        self.assertEqual(v1_loaded.version, 1)
        self.assertEqual(v1_loaded.slope_magnitude, 0.0)
        with self.assertRaises(ValueError):
            QaTelemetryRecord.unpack(v1.pack() + b"\x00" * 7)  # 263 bytes

        with tempfile.TemporaryDirectory() as tmp:
            bin_path = pathlib.Path(tmp) / "telemetry.bin"
            bin_path.write_bytes(
                v2.pack()
                + dataclasses.replace(v2, sim_tick_index=824, call_seq=1184).pack()
            )
            loaded_file = load_telemetry_bin(bin_path)
            self.assertEqual([r.sim_tick_index for r in loaded_file], [823, 824])
            self.assertEqual([r.version for r in loaded_file], [2, 2])
            self.assertAlmostEqual(
                loaded_file[1].slope_magnitude, 0.29208162, places=7
            )
            # CSV export carries the diagnostic channels.
            csv_path = pathlib.Path(tmp) / "telemetry.csv"
            export_csv(loaded_file, csv_path)
            csv_text = csv_path.read_text(encoding="utf-8")
            self.assertIn("slope_magnitude", csv_text)
            self.assertIn("lat_accel_f", csv_text)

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
            self.assertNotIn("AUDIO_TRACE=1", text)

            audio_fixture = pathlib.Path(__file__).resolve().parents[1] / "analysis/qa_harness/scenarios/audio_c0_crash.json"
            audio_scenario = resolve_scenario(str(audio_fixture))
            write_shim_config(cfg, audio_scenario, mode="batch")
            self.assertIn("AUDIO_TRACE=1", cfg.read_text(encoding="utf-8"))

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

    def test_original_replay_format_sign_and_synthetic_dat_digest(self):
        dat_bytes = make_synthetic_dat_bytes()
        self.assertEqual(resolve_vehicle_resource_id(2, 8), 261)
        self.assertEqual(resolve_vehicle_resource_id(2, -1), 253)
        self.assertEqual(mask_to_vehicle_input(names_to_mask("up,left")), (1.0, 0.0, 1.0))
        self.assertEqual(mask_to_original_input(names_to_mask("up,left")), (-1.0, 1.0, 0))
        self.assertEqual(mask_to_original_input(names_to_mask("up,right")), (1.0, 1.0, 0))
        self.assertEqual(mask_to_original_input(names_to_mask("up,down")), (0.0, 0.0, 0))
        self.assertEqual(names_to_mask("rear"), 0x80)
        self.assertEqual(mask_to_names(0x80), ["rear"])
        self.assertEqual(mask_to_original_input(0x80), (0.0, 0.0, 0))

        state_info, digest = compute_original_initial_state_and_digest(dat_bytes, 0, 2, 8)
        self.assertTrue(math.isfinite(state_info["pos_y"]))
        self.assertNotEqual(digest, 0)

        sim_recs = [
            make_sample_record(sim_tick_index=0, call_seq=0, input_mask=names_to_mask("up")),
            make_sample_record(sim_tick_index=1, call_seq=1, input_mask=names_to_mask("up,left")),
            make_sample_record(sim_tick_index=2, call_seq=2, input_mask=names_to_mask("up,right")),
        ]
        orig_replay = telemetry_to_original_replay(
            sim_recs, dat_source=dat_bytes, course=0, model=2, variant=8
        )
        self.assertIn("MCR-ORIGINAL-REPLAY 1 1", orig_replay)
        self.assertIn("context 0 261 2 8", orig_replay)
        self.assertIn(f"start 0.0083333333333333332 {digest:x} 3", orig_replay)
        self.assertIn("input 0 0 1 0", orig_replay)
        self.assertIn("input 1 -1 1 0", orig_replay)   # left -> -1 steering
        self.assertIn("input 2 1 1 0", orig_replay)    # right -> +1 steering
        self.assertNotIn("-0 ", orig_replay)

        v2 = original_replay_to_mcrtrace(orig_replay)
        self.assertIn("INPUT,1,1,0,1", v2)
        self.assertIn("INPUT,2,1,0,-1", v2)
        roundtrip = mcrtrace_to_original_replay(
            v2, dat_source=dat_bytes, course=0, model=2, variant=8
        )
        self.assertEqual(roundtrip, orig_replay)

        trimmed = _trim_mcrtrace_to_steps(orig_replay, 2)
        self.assertIn(f"start 0.0083333333333333332 {digest:x} 2", trimmed)
        self.assertIn("input 1 -1 1 0", trimmed)
        self.assertNotIn("input 2 ", trimmed)

        sc_fs = resolve_scenario("false_start")
        self.assertTrue(sc_fs.allow_false_start)
        sc_orig = scenario_to_original_replay(resolve_scenario("left_turn"), dat_source=dat_bytes)
        self.assertIn("input 120 -1 1 0", sc_orig)
        with tempfile.TemporaryDirectory() as tmp:
            cfg = pathlib.Path(tmp) / "fs_config.txt"
            write_shim_config(cfg, sc_fs, mode="batch")
            self.assertIn("ALLOW_FALSE_START=1", cfg.read_text(encoding="utf-8"))

    def test_native_capability_regex_and_original_vehicle_state_csv_parser(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = pathlib.Path(tmp)
            stub = tmp_path / "mcr_race_viewer_mcr10_stub"
            stub.write_text(
                "#!/bin/sh\n"
                "echo 'Usage: viewer [--drive] [--original-drive-replay PATH.mcrtrace] "
                "[--legacy-drive] [--legacy-drive-replay PATH.mcrtrace] "
                "[--drive-diagnostic-trace PATH.csv] [--drive-capture-at TICK PATH.ppm]'\n",
                encoding="utf-8",
            )
            stub.chmod(stub.stat().st_mode | stat.S_IXUSR)
            caps = probe_native_capabilities(stub)
            self.assertTrue(caps.supports_original_drive_replay)
            self.assertTrue(caps.supports_legacy_drive_replay)
            self.assertFalse(caps.supports_drive_replay)  # --legacy-drive-replay must NOT match!

            csv_path = tmp_path / "orig_diag.csv"
            csv_path.write_bytes(
                b"tick,input_steering,input_throttle,pos_x,pos_y,pos_z,"
                b"vel_x,vel_y,vel_z,yaw,pitch,roll,speed,grip,contact,"
                b"face_id,surface_index,barrier_collision,skid_segments\n"
                b"1,-1,1,-0.021,-2.499,0,0,0.048,0,1.57,0,0,0.048,\x01,2,10,0,0,0\n"
                b"2,-1,1,-0.021,-2.497,0,0,0.096,0,1.58,0,0,0.096,\x00,2,10,0,0,4\n"
            )
            schema, recs = load_native_diagnostic_csv_with_schema(csv_path)
            self.assertEqual(schema, "original_vehicle_state")
            self.assertEqual(len(recs), 2)
            self.assertEqual(recs[0].input_steering, -1.0)
            self.assertAlmostEqual(recs[0].map_y_units, -2.499)
            self.assertEqual(recs[0].grip, 1)
            self.assertEqual(recs[1].grip, 0)
            self.assertEqual(recs[1].skid_segments, 4)
            self.assertEqual(recs[0].face_id, 10)

            bad_csv = tmp_path / "bad.csv"
            bad_csv.write_text("", encoding="utf-8")
            with self.assertRaises(ValueError):
                load_native_diagnostic_csv_with_schema(bad_csv)

    def test_compare_runs_rejects_empty_truncated_noncontiguous_and_false_starts(self):
        with tempfile.TemporaryDirectory() as tmp:
            out_dir = pathlib.Path(tmp) / "out"
            o0 = make_sample_record(sim_tick_index=0, call_seq=0, pos_x=0.0, pos_y=0.0, speed=0.0, yaw=1.5)
            o1 = make_sample_record(sim_tick_index=1, call_seq=1, pos_x=0.0, pos_y=0.1, speed=1.0, yaw=1.5)
            n0 = NativeTickRecord(1, 0.0, 0.0, 1.5, 0.0, 0.0)
            n1 = NativeTickRecord(2, 0.0, 0.1, 1.5, 0.0, 1.0)

            with self.assertRaises(ValueError):
                compare_runs([], [n0], out_dir=out_dir)
            with self.assertRaises(ValueError):
                compare_runs([o0], [], out_dir=out_dir)
            with self.assertRaises(ValueError):
                compare_runs([o0, o1], [n0], out_dir=out_dir)
            with self.assertRaises(ValueError):
                compare_runs([o0], [n0], expected_ticks=2, out_dir=out_dir)
            with self.assertRaises(ValueError):
                compare_runs([o1], [n0], out_dir=out_dir)  # sim_tick_index != 0
            with self.assertRaises(ValueError):
                compare_runs([o0], [NativeTickRecord(0, 0.0, 0.0, 1.5, 0.0, 0.0)], out_dir=out_dir)
            with self.assertRaises(ValueError):
                compare_runs(
                    [make_sample_record(sim_tick_index=0, call_seq=0, speed=float("nan"))],
                    [n0],
                    out_dir=out_dir,
                )

            fs_rec = make_sample_record(
                sim_tick_index=0,
                call_seq=36,
                flags=QA_FLAG_ON_GROUND | QA_FLAG_FALSE_START,
                countdown_stage=0,
                input_mask=names_to_mask("up"),
            )
            self.assertEqual(classify_original_run([fs_rec])["outcome"], "false_start")
            with self.assertRaises(ValueError):
                compare_runs([fs_rec], [n0], out_dir=out_dir)
            fs_report = compare_runs(
                [fs_rec], [n0], out_dir=out_dir, allow_false_start=True
            )
            self.assertEqual(fs_report["original_run_status"]["outcome"], "false_start")

    def test_stub_mcr10_viewer_end_to_end_compare(self):
        dat_bytes = make_synthetic_dat_bytes()
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = pathlib.Path(tmp)
            dat_path = tmp_path / "datfile.dat"
            dat_path.write_bytes(dat_bytes)

            stub = tmp_path / "stub_mcr10_viewer.py"
            stub.write_text(
                "#!/usr/bin/env python3\n"
                "import sys\n"
                "from pathlib import Path\n"
                "args = sys.argv[1:]\n"
                "if '--help' in args:\n"
                "    print('Usage: viewer [--drive] [--original-drive-replay P] "
                "[--legacy-drive] [--legacy-drive-replay P] "
                "[--drive-diagnostic-trace P] [--drive-capture-at T P]')\n"
                "    sys.exit(0)\n"
                "replay_path = Path(args[args.index('--original-drive-replay') + 1])\n"
                "txt = replay_path.read_text()\n"
                "assert txt.startswith('MCR-ORIGINAL-REPLAY 1 1'), txt\n"
                "assert 'input 1 -1 1 0' in txt, txt\n"
                "csv_path = Path(args[args.index('--drive-diagnostic-trace') + 1])\n"
                "csv_path.write_text(\n"
                "    'tick,input_steering,input_throttle,pos_x,pos_y,pos_z,'\n"
                "    'vel_x,vel_y,vel_z,yaw,pitch,roll,speed,grip,contact,'\n"
                "    'face_id,surface_index,barrier_collision,skid_segments\\n'\n"
                "    '1,0,1,-0.021,-2.500,1.5,0,0.05,0,1.570796,0,0,0.05,1,2,1,0,0,0\\n'\n"
                "    '2,-1,1,-0.021,-2.498,1.5,0,0.10,0,1.571500,0,0,0.10,1,2,1,0,0,0\\n'\n"
                ")\n"
                "if '--drive-capture-at' in args:\n"
                "    idx = args.index('--drive-capture-at')\n"
                "    tick = int(args[idx + 1])\n"
                "    out = Path(args[idx + 2])\n"
                "    out.write_bytes(b'P6\\n4 4\\n255\\n' + bytes([10, 20, 30] * 16))\n"
                "    print(f'drive_capture=target_tick={tick} actual_tick={tick} path={out}')\n",
                encoding="utf-8",
            )
            stub.chmod(stub.stat().st_mode | stat.S_IXUSR)

            sim_recs = [
                make_sample_record(
                    sim_tick_index=0, call_seq=360,
                    pos_x=-0.021, pos_y=-2.500, speed=0.05, yaw=1.570796,
                    input_mask=names_to_mask("up"),
                ),
                make_sample_record(
                    sim_tick_index=1, call_seq=361,
                    pos_x=-0.021, pos_y=-2.498, speed=0.10, yaw=1.571500,
                    input_mask=names_to_mask("up,left"),
                ),
            ]
            orig_frames = tmp_path / "orig_frames"
            orig_frames.mkdir()
            (orig_frames / "frame_000000.ppm").write_bytes(make_ppm_bytes(4, 4, (10, 20, 30)))
            trace = tmp_path / "v2.mcrtrace"
            trace.write_text(telemetry_to_mcrtrace(sim_recs), encoding="utf-8")

            nat = run_native_replay(
                trace,
                tmp_path / "native",
                course=0,
                model=2,
                variant=8,
                capture_ticks=[1],
                viewer_path=stub,
                dat_path=dat_path,
                backend="auto",
            )
            self.assertEqual(nat.mode, "original-drive-replay")
            self.assertEqual(nat.schema, "original_vehicle_state")
            report = compare_runs(
                sim_recs,
                nat.records,
                orig_frames_dir=orig_frames,
                native_frames_dir=tmp_path / "native" / "frames",
                out_dir=tmp_path / "cmp",
                native_mode=nat.mode,
                native_schema=nat.schema,
                expected_ticks=2,
            )
            self.assertEqual(report["original_run_status"]["outcome"], "valid_drive")
            self.assertIsNone(report["first_raw_divergence"])
            self.assertIsNone(report["first_relative_divergence"])
            self.assertEqual(report["image_comparisons"][0]["mae_rgb"], 0.0)


class HeadlessViewerEnvironmentTests(unittest.TestCase):
    def test_callers_display_and_driver_are_not_inherited(self):
        from analysis.qa_harness.native_adapter import headless_environment

        desktop = {"DISPLAY": ":1", "WAYLAND_DISPLAY": "wayland-1",
                   "XAUTHORITY": "/home/x/.Xauthority",
                   "SDL_VIDEODRIVER": "x11", "SDL_VIDEO_DRIVER": "x11"}
        with unittest.mock.patch.dict(os.environ, desktop):
            env = headless_environment()
        self.assertFalse({"DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY"} & env.keys())
        self.assertEqual(env["SDL_VIDEODRIVER"], "offscreen")
        self.assertEqual(env["SDL_VIDEO_DRIVER"], "offscreen")


if __name__ == "__main__":
    unittest.main()
