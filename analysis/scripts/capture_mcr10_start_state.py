#!/usr/bin/env python3
"""Capture active-race start arrays and player pose with process_vm_readv.

This is a local QA probe for the pinned Asphalt Duell build. It sends only the
existing isolated runner's menu clicks; it does not send driving input. It
records the first sample with coordinator tick > 0 and waits for a scheduled
headless screenshot of the static start camera.
"""
from __future__ import annotations

import argparse
import ctypes
import json
import os
import struct
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]

RUNNER = REPO / "analysis/scripts/run-mcr03-wine.sh"
DEFAULT_ISO = Path("/run/media/nerver/Asphalt Duell")
PLAYER_CAR_OFFSET = 0x234B8
XYZ_POINTER_OFFSET = 0x7CDC
YAW_POINTER_OFFSET = 0x7CE0
PARTICIPANT_MAP_OFFSET = 0x2B0BC
PARTICIPANT_FLAGS_OFFSET = 0x2AF9C
PARTICIPANT_COUNT_OFFSET = 0x41000
SELECTED_COURSE_ID_OFFSET = 0x414B0
START_SELECTOR_OFFSET = 0x3034
START_PROFILE_INDEX_OFFSET = 0x33A4
START_SLOT_MAP_OFFSET = 0x337C
RENDERER_GLOBAL_ADDRESS = 0x0046F164
RENDERER_CAMERA_X_OFFSET = 0x3D8
RENDERER_CAMERA_Y_OFFSET = 0x3E8
PLAYER_STATE_OFFSET = 0x6F8
PLAYER_STATE_SIZE = 0x448
COORDINATOR_VTABLE = 0x0045CED0
TRACE_RUN_ROOT = REPO / "analysis/raw/runtime-traces/mcr03/followup"
DEDICATED_WINEPREFIX = REPO / "analysis/raw/wine-mcr03"


class IOVec(ctypes.Structure):
    _fields_ = [("iov_base", ctypes.c_void_p), ("iov_len", ctypes.c_size_t)]


LIBC = ctypes.CDLL(None, use_errno=True)
LIBC.process_vm_readv.argtypes = [
    ctypes.c_int, ctypes.POINTER(IOVec), ctypes.c_ulong,
    ctypes.POINTER(IOVec), ctypes.c_ulong, ctypes.c_ulong,
]
LIBC.process_vm_readv.restype = ctypes.c_ssize_t


def read_remote(pid: int, address: int, size: int) -> bytes | None:
    if size <= 0:
        return None
    buffer = ctypes.create_string_buffer(size)
    local = IOVec(ctypes.cast(buffer, ctypes.c_void_p), size)
    remote = IOVec(ctypes.c_void_p(address), size)
    ctypes.set_errno(0)
    count = LIBC.process_vm_readv(
        pid, ctypes.byref(local), 1, ctypes.byref(remote), 1, 0)
    return buffer.raw if count == size else None


def parse_proc_environ(blob: bytes) -> dict[str, str]:
    result: dict[str, str] = {}
    for item in blob.split(b"\x00"):
        key, sep, value = item.partition(b"=")
        if sep:
            result[os.fsdecode(key)] = os.fsdecode(value)
    return result


def matches_game_candidate(
    comm: str,
    cmdline: str,
    environ: dict[str, str],
    expected_wineprefix: Path,
    trace_run_root: Path,
    preexisting_run_dirs: set[Path],
) -> bool:
    """Fail-closed identity check for one live /proc candidate's metadata."""
    if not comm.lower().startswith("asphaltduell"):
        return False
    if "asphaltduell.exe" not in cmdline.lower():
        return False
    if environ.get("WINEPREFIX") != str(expected_wineprefix):
        return False
    raw_run_dir = environ.get("MCR03_RUN_DIR")
    if not raw_run_dir:
        return False
    run_dir = Path(raw_run_dir)
    root = trace_run_root.resolve()
    try:
        resolved = run_dir.resolve(strict=True)
    except OSError:
        return False
    return (
        resolved.parent == root
        and resolved.is_dir()
        and resolved not in preexisting_run_dirs
    )


def existing_trace_run_dirs(root: Path = TRACE_RUN_ROOT) -> set[Path]:
    try:
        return {path.resolve() for path in root.iterdir() if path.is_dir()}
    except OSError:
        return set()


def read_action_clock_start(run_dir: Path) -> float | None:
    """Read the inner session's monotonic action-clock timestamp."""
    try:
        raw = (run_dir / "action-clock-start-monotonic-ns").read_text(encoding="ascii").strip()
        if not raw.isdigit():
            return None
        return int(raw) / 1_000_000_000
    except (OSError, ValueError):
        return None


def late_camera_deadline(action_clock_started_at: float, capture_sec: int) -> float:
    """Return a target just before the inner session's scheduled screenshot."""
    return action_clock_started_at + capture_sec - 0.3


def find_game_process(
    preexisting_run_dirs: set[Path],
    proc_root: Path = Path("/proc"),
    expected_wineprefix: Path = DEDICATED_WINEPREFIX,
    trace_run_root: Path = TRACE_RUN_ROOT,
) -> tuple[int, Path] | None:
    """Find only the game belonging to this new isolated-runner invocation.

    Wine may reparent its Windows process away from the runner's Linux process
    tree, so scan /proc globally but bind identity to both task-specific env
    values and a newly-created direct child of the isolated trace directory.
    Inaccessible environ files are rejected; there is no game-name fallback.
    """
    for entry in proc_root.iterdir():
        if not entry.name.isdigit():
            continue
        pid = int(entry.name)
        try:
            stat = (entry / "stat").read_text()
            rparen = stat.rfind(")")
            comm = stat[stat.find("(") + 1:rparen]
            state = stat[rparen + 2:].split()[0]
            if state in {"Z", "X"}:
                continue
            cmdline = (entry / "cmdline").read_bytes().replace(
                b"\x00", b" ").decode("latin1", errors="ignore")
            environ = parse_proc_environ((entry / "environ").read_bytes())
        except (OSError, ValueError, IndexError):
            continue
        if not matches_game_candidate(
            comm, cmdline, environ, expected_wineprefix, trace_run_root,
            preexisting_run_dirs,
        ):
            continue
        try:
            os.kill(pid, 0)
        except OSError:
            continue
        return pid, Path(environ["MCR03_RUN_DIR"]).resolve()
    return None


def read_camera_sample(pid: int, coordinator: int) -> dict | None:
    """Read a compact, separately-timestamped renderer/camera sample."""
    tick_blob = read_remote(pid, coordinator + 0x16D4, 4)
    count_blob = read_remote(pid, coordinator + PARTICIPANT_COUNT_OFFSET, 4)
    renderer_global_blob = read_remote(pid, RENDERER_GLOBAL_ADDRESS, 4)
    if not tick_blob or not count_blob or not renderer_global_blob:
        return None
    tick = u32(tick_blob)
    participant_count = struct.unpack("<i", count_blob)[0]
    slots = max(8, min(16, participant_count))
    map_blob = read_remote(pid, coordinator + PARTICIPANT_MAP_OFFSET, slots * 4)
    flags_blob = read_remote(pid, coordinator + PARTICIPANT_FLAGS_OFFSET, slots * 4)
    renderer_base = u32(renderer_global_blob)
    renderer_owner = renderer_base + 0xBFB8 if renderer_base else 0
    if not map_blob or not flags_blob or not renderer_owner:
        return None
    participants = []
    for entry in range(min(max(participant_count, 0), slots)):
        driver_index = struct.unpack_from("<i", map_blob, entry * 4)[0]
        driver_flags = (
            struct.unpack_from("<I", flags_blob, driver_index * 4)[0]
            if 0 <= driver_index < slots else None)
        origin = []
        delta = []
        for base_offset, values in [
            (RENDERER_CAMERA_X_OFFSET, origin),
            (0x3B8, delta),
        ]:
            x = read_remote(pid, renderer_owner + base_offset + entry * 4, 4)
            y_offset = (RENDERER_CAMERA_Y_OFFSET if base_offset == RENDERER_CAMERA_X_OFFSET
                        else 0x3C8)
            y = read_remote(pid, renderer_owner + y_offset + entry * 4, 4)
            values.extend([
                struct.unpack("<i", x)[0] if x else None,
                struct.unpack("<i", y)[0] if y else None,
            ])
        driver_base = (
            coordinator + PLAYER_CAR_OFFSET + driver_index * 3000
            if 0 <= driver_index < slots else 0)
        world_a = read_remote(pid, driver_base + 0x6F8, 24) if driver_base else None
        world_b = read_remote(pid, driver_base + 0x750, 24) if driver_base else None
        scale_blob = read_remote(pid, driver_base + 0x7DC, 4) if driver_base else None
        scratch_blob = read_remote(pid, driver_base + 0xB68, 12) if driver_base else None
        participants.append({
            "participant_entry": entry,
            "driver_index": driver_index,
            "driver_flags": driver_flags,
            "driver_world_vector_6f8_f64_xyz": (
                list(struct.unpack("<3d", world_a)) if world_a else None),
            "driver_world_vector_750_f64_xyz": (
                list(struct.unpack("<3d", world_b)) if world_b else None),
            "driver_camera_scale_7dc_f32": (
                struct.unpack("<f", scale_blob)[0] if scale_blob else None),
            "driver_camera_scratch_b68_f32_xyz": (
                list(struct.unpack("<3f", scratch_blob)) if scratch_blob else None),
            "camera_raster_origin_xy": origin,
            "camera_raster_delta_xy": delta,
        })
    view_obj = coordinator + 0x843C
    matrix_blob = read_remote(pid, view_obj + 0x1AC10, 0x20)
    shift_blob = read_remote(pid, view_obj + 0x1AC90, 8)
    dimensions_blob = read_remote(pid, coordinator + 0x41068, 8)
    return {
        "tick": tick,
        "participant_count": participant_count,
        "participant_map_raw_hex": map_blob.hex(),
        "participant_flags_raw_hex": flags_blob.hex(),
        "participants": participants,
        "renderer_owner_address": f"0x{renderer_owner:08X}",
        "view_dimensions_xy_i32": (
            list(struct.unpack("<2i", dimensions_blob)) if dimensions_blob else None),
        "view_matrix_1ac10_to_1ac2f": (
            list(struct.unpack("<8f", matrix_blob)) if matrix_blob else None),
        "view_shift_1ac90_1ac97": (
            list(struct.unpack("<2f", shift_blob)) if shift_blob else None),
    }


def read_writable_regions(pid: int) -> list[tuple[int, int]]:
    regions: list[tuple[int, int]] = []
    try:
        lines = Path(f"/proc/{pid}/maps").read_text().splitlines()
    except OSError:
        return regions
    for line in lines:
        parts = line.split(None, 5)
        if len(parts) < 2:
            continue
        low_s, high_s = parts[0].split("-")
        low, high = int(low_s, 16), int(high_s, 16)
        perms = parts[1]
        if perms.startswith("rw") and "s" not in perms and low < 0x40000000 and high - low <= 64 * 1024 * 1024:
            regions.append((low, high))
    return regions


def scan_for_coordinator(pid: int) -> int | None:
    needle = struct.pack("<I", COORDINATOR_VTABLE)
    for low, high in read_writable_regions(pid):
        for address in range(low, high, 1024 * 1024):
            blob = read_remote(pid, address, min(1024 * 1024, high - address))
            if not blob:
                continue
            cursor = 0
            while True:
                offset = blob.find(needle, cursor)
                if offset < 0:
                    break
                cursor = offset + 1
                candidate = address + offset
                if candidate & 3:
                    continue
                divisor = read_remote(pid, candidate + PLAYER_CAR_OFFSET + 0x8B8, 4)
                if divisor and struct.unpack("<i", divisor)[0] > 0:
                    return candidate
    return None


def f64(blob: bytes, offset: int) -> float:
    return struct.unpack_from("<d", blob, offset)[0]


def f32(blob: bytes, offset: int) -> float:
    return struct.unpack_from("<f", blob, offset)[0]


def u32(blob: bytes, offset: int = 0) -> int:
    return struct.unpack_from("<I", blob, offset)[0]


def decode_start_configuration_sample(
    coordinator: int,
    selector_blob: bytes | None,
    profile_index_blob: bytes | None,
    slot_map_blob: bytes | None,
) -> dict:
    """Decode fields sampled after the first observed tick > 0.

    These current values are not the pre-copy descriptor or seed-time state.
    """
    selector = (
        struct.unpack("<i", selector_blob)[0]
        if selector_blob and len(selector_blob) == 4 else None)
    profile_index = (
        struct.unpack("<i", profile_index_blob)[0]
        if profile_index_blob and len(profile_index_blob) == 4 else None)
    slot_map = (
        list(struct.unpack("<8i", slot_map_blob))
        if slot_map_blob and len(slot_map_blob) == 8 * 4 else None)
    return {
        "sample_phase": "first_observed_coordinator_tick_gt_0_after_scan",
        "sample_time_boundary": (
            "post-setup sample; does not establish the pre-copy map or "
            "immediate post-seed pose"),
        "start_selector_3034_field_address":
            f"0x{coordinator + START_SELECTOR_OFFSET:08X}",
        "start_selector_3034_at_sample": selector,
        "start_selector_3034_raw_hex": (
            selector_blob.hex() if selector_blob and len(selector_blob) == 4 else None),
        "profile_index_33a4_field_address":
            f"0x{coordinator + START_PROFILE_INDEX_OFFSET:08X}",
        "profile_index_33a4_at_sample": profile_index,
        "profile_index_33a4_raw_hex": (
            profile_index_blob.hex()
            if profile_index_blob and len(profile_index_blob) == 4 else None),
        "coordinator_slot_map_337c_field_address":
            f"0x{coordinator + START_SLOT_MAP_OFFSET:08X}",
        "coordinator_slot_map_337c_at_sample": slot_map,
        "coordinator_slot_map_337c_raw_hex": (
            slot_map_blob.hex()
            if slot_map_blob and len(slot_map_blob) == 8 * 4 else None),
    }


def build_clicks(course: int, model_row: int) -> tuple[list[str], int, list[dict[str, int | str]]]:
    # These state-gated times were established by isolated captures: the old
    # sec15 Return missed the trailer window; sec60 Return reaches the main
    # menu; checkpoints then navigate through the car/course selectors.
    cmd: list[str] = ["--key-hold-after", "60", "Return", "100"]
    for sec, x, y in [
        (76, 82, 110), (80, 82, 110), (86, 82, 398),
        (94, 530, 410), (100, 443, 449),
    ]:
        cmd += ["--click-after", str(sec), str(x), str(y)]
    last_model_click = 100
    for index in range(model_row):
        last_model_click = 110 + index * 3
        cmd += ["--click-after", str(last_model_click), "530", "373"]
    enter_course_sec = max(120, last_model_click + 7 if model_row else 120)
    cmd += ["--click-after", str(enter_course_sec), "438", "432"]

    route: list[dict[str, int | str]] = []
    sec = enter_course_sec + 6  # selector is visible four seconds after entry
    if course:
        for _ in range(course // 5):
            cmd += ["--click-after", str(sec), "580", "238"]
            route.append({"runner_second": sec, "action": ">>", "x": 580, "y": 238})
            sec += 2
        for _ in range(course % 5):
            cmd += ["--click-after", str(sec), "513", "238"]
            route.append({"runner_second": sec, "action": ">", "x": 513, "y": 238})
            sec += 2
    start_sec = max(enter_course_sec + 12, sec + 6)
    cmd += ["--click-after", str(start_sec), "443", "449"]
    return cmd, start_sec, route


def capture(course: int, model_row: int, iso: Path, outdir: Path) -> dict:
    outdir.mkdir(parents=True, exist_ok=True)
    label = f"mcr10-start-course-{course:02d}-model-{model_row}"
    clicks, start_sec, route = build_clicks(course, model_row)
    capture_sec = start_sec + 8
    timeout_sec = capture_sec + 3
    cmd = ["bash", str(RUNNER), *clicks,
           "--capture-at", str(capture_sec), str(iso)]
    env = os.environ.copy()
    env["MCR03_TIMEOUT_SECONDS"] = str(timeout_sec)
    env["MCR03_CAPTURE_DELAY_SECONDS"] = str(capture_sec)
    env["MCR03_CAPTURE_SCREEN"] = "1"
    env["MCR09_INPUT_SEQUENCE"] = "0"
    log_path = outdir / f"{label}-runner.log"
    print(f"[{label}] route={route} runner_timeout={timeout_sec}s capture_at={capture_sec}s")
    preexisting_run_dirs = existing_trace_run_dirs()
    with log_path.open("w", encoding="utf-8") as log:
        wrapper_started_at = time.monotonic()
        proc = subprocess.Popen(cmd, cwd=REPO, env=env, stdout=log,
                                stderr=subprocess.STDOUT)
    game_pid = None
    game_run_dir = None
    game_seen_at = None
    coordinator = None
    try:
        wait_start = time.monotonic()
        while time.monotonic() - wait_start < 120:
            if proc.poll() is not None:
                raise RuntimeError(f"runner exited early: {proc.returncode}; see {log_path}")
            candidate = find_game_process(preexisting_run_dirs)
            if candidate:
                game_pid, game_run_dir = candidate
                game_seen_at = time.monotonic()
                break
            time.sleep(0.25)
        if not game_pid:
            raise TimeoutError("timed out waiting for AsphaltDuell.exe")
        action_clock_started_at = None
        for _ in range(50):
            action_clock_started_at = read_action_clock_start(game_run_dir)
            if action_clock_started_at is not None:
                break
            if proc.poll() is not None:
                raise RuntimeError("runner exited before action-clock marker appeared")
            time.sleep(0.1)
        if action_clock_started_at is None:
            raise RuntimeError(f"missing action-clock marker in {game_run_dir}")
        scan_start = time.monotonic()
        while time.monotonic() - scan_start < 160:
            if proc.poll() is not None:
                raise RuntimeError(f"runner exited before coordinator scan: {proc.returncode}")
            coordinator = scan_for_coordinator(game_pid)
            if coordinator:
                break
            time.sleep(0.2)
        if not coordinator:
            raise TimeoutError("timed out finding race coordinator")

        player_car = coordinator + PLAYER_CAR_OFFSET
        first_observed_active_sample = None
        late_camera = None
        probe_start = time.monotonic()
        late_camera_target = late_camera_deadline(action_clock_started_at, capture_sec)
        while proc.poll() is None:
            tick_blob = read_remote(game_pid, coordinator + 0x16D4, 4)
            if tick_blob is None:
                break
            tick = u32(tick_blob)
            if tick > 0 and first_observed_active_sample is None:
                xyz_ptr_blob = read_remote(game_pid, coordinator + XYZ_POINTER_OFFSET, 4)
                yaw_ptr_blob = read_remote(game_pid, coordinator + YAW_POINTER_OFFSET, 4)
                car_blob = read_remote(game_pid, player_car + PLAYER_STATE_OFFSET, PLAYER_STATE_SIZE)
                xyz_ptr = u32(xyz_ptr_blob) if xyz_ptr_blob else 0
                yaw_ptr = u32(yaw_ptr_blob) if yaw_ptr_blob else 0
                count_blob = read_remote(
                    game_pid, coordinator + PARTICIPANT_COUNT_OFFSET, 4)
                selected_id_blob = read_remote(
                    game_pid, coordinator + SELECTED_COURSE_ID_OFFSET, 4)
                selected_id = u32(selected_id_blob) if selected_id_blob else None
                participant_count = struct.unpack("<i", count_blob)[0] if count_blob else 0
                driver_slots = max(8, min(16, participant_count))
                xyz_blob = read_remote(game_pid, xyz_ptr, driver_slots * 12) if xyz_ptr else None
                yaw_blob = read_remote(game_pid, yaw_ptr, driver_slots * 4) if yaw_ptr else None
                map_blob = read_remote(
                    game_pid, coordinator + PARTICIPANT_MAP_OFFSET, driver_slots * 4)
                flags_blob = read_remote(
                    game_pid, coordinator + PARTICIPANT_FLAGS_OFFSET, driver_slots * 4)
                selector_blob = read_remote(
                    game_pid, coordinator + START_SELECTOR_OFFSET, 4)
                profile_index_blob = read_remote(
                    game_pid, coordinator + START_PROFILE_INDEX_OFFSET, 4)
                slot_map_blob = read_remote(
                    game_pid, coordinator + START_SLOT_MAP_OFFSET, 8 * 4)
                player_start_correction_blob = read_remote(
                    game_pid, player_car + 0x80C, 4)
                player_start_correction = (
                    struct.unpack("<f", player_start_correction_blob)[0]
                    if player_start_correction_blob else None)
                renderer_global_blob = read_remote(
                    game_pid, RENDERER_GLOBAL_ADDRESS, 4)
                renderer_base = u32(renderer_global_blob) if renderer_global_blob else 0
                renderer_owner = renderer_base + 0xBFB8 if renderer_base else 0
                slots = []
                for slot in range(driver_slots):
                    item = {"driver_index": slot, "xyz": None, "yaw": None}
                    if xyz_blob and yaw_blob:
                        item["xyz"] = list(struct.unpack_from("<3f", xyz_blob, slot * 12))
                        item["yaw"] = struct.unpack_from("<f", yaw_blob, slot * 4)[0]
                    car_blob = read_remote(
                        game_pid,
                        coordinator + PLAYER_CAR_OFFSET + slot * 3000 + PLAYER_STATE_OFFSET,
                        PLAYER_STATE_SIZE)
                    camera_scale_blob = read_remote(
                        game_pid,
                        coordinator + PLAYER_CAR_OFFSET + slot * 3000 + 0x7DC, 4)
                    camera_scratch_blob = read_remote(
                        game_pid,
                        coordinator + PLAYER_CAR_OFFSET + slot * 3000 + 0xB68, 12)
                    item["camera_scale_7dc_f32"] = (
                        struct.unpack("<f", camera_scale_blob)[0]
                        if camera_scale_blob else None)
                    item["camera_scratch_b68_f32_xyz"] = (
                        list(struct.unpack("<3f", camera_scratch_blob))
                        if camera_scratch_blob else None)
                    if car_blob:
                        item["direct_state"] = {
                            "xyz": [f64(car_blob, 0), f64(car_blob, 8), f64(car_blob, 16)],
                            "velocity_xyz": [f64(car_blob, 0x40), f64(car_blob, 0x48), f64(car_blob, 0x50)],
                            "forward_xy": [f64(car_blob, 0x58), f64(car_blob, 0x60)],
                            "yaw": f64(car_blob, 0x78),
                            "steering": f32(car_blob, 0x19C),
                            "throttle": f32(car_blob, 0x1A0),
                        }
                    slots.append(item)
                participants = []
                if participant_count > 0 and map_blob and flags_blob:
                    for entry in range(min(participant_count, driver_slots)):
                        driver_index = struct.unpack_from("<i", map_blob, entry * 4)[0]
                        entry_flags = struct.unpack_from("<I", flags_blob, entry * 4)[0]
                        driver_flags = (
                            struct.unpack_from("<I", flags_blob, driver_index * 4)[0]
                            if 0 <= driver_index < driver_slots else None)
                        camera_x = camera_y = None
                        camera_dx = camera_dy = None
                        camera_raw_hex = None
                        if renderer_owner:
                            x_blob = read_remote(
                                game_pid, renderer_owner + RENDERER_CAMERA_X_OFFSET + entry * 4, 4)
                            y_blob = read_remote(
                                game_pid, renderer_owner + RENDERER_CAMERA_Y_OFFSET + entry * 4, 4)
                            dx_blob = read_remote(
                                game_pid, renderer_owner + 0x3B8 + entry * 4, 4)
                            dy_blob = read_remote(
                                game_pid, renderer_owner + 0x3C8 + entry * 4, 4)
                            camera_x = struct.unpack("<i", x_blob)[0] if x_blob else None
                            camera_y = struct.unpack("<i", y_blob)[0] if y_blob else None
                            camera_dx = struct.unpack("<i", dx_blob)[0] if dx_blob else None
                            camera_dy = struct.unpack("<i", dy_blob)[0] if dy_blob else None
                            if x_blob and y_blob and dx_blob and dy_blob:
                                camera_raw_hex = (x_blob + y_blob + dx_blob + dy_blob).hex()
                        participants.append({
                            "participant_entry": entry,
                            "driver_index": driver_index,
                            "entry_flags": entry_flags,
                            "driver_flags": driver_flags,
                            "input_target_by_static_flag_rule": (
                                0 <= driver_index < driver_slots
                                and (driver_flags & 2) == 0
                                if driver_flags is not None else False),
                            "camera_raster_origin_xy": [camera_x, camera_y],
                            "camera_raster_delta_xy": [camera_dx, camera_dy],
                            "camera_fields_raw_hex": camera_raw_hex,
                        })
                view_obj = coordinator + 0x843C
                view_matrix_blob = read_remote(game_pid, view_obj + 0x1AC10, 0x20)
                view_shift_blob = read_remote(game_pid, view_obj + 0x1AC90, 8)
                view_dimensions_blob = read_remote(game_pid, coordinator + 0x41068, 8)
                view_matrix = (
                    list(struct.unpack("<8f", view_matrix_blob))
                    if view_matrix_blob else None)
                view_shift = (
                    list(struct.unpack("<2f", view_shift_blob))
                    if view_shift_blob else None)
                first_observed_active_sample = {
                    "host_elapsed_since_probe_start_s": round(time.monotonic() - probe_start, 4),
                    "host_elapsed_since_game_process_seen_s": round(time.monotonic() - game_seen_at, 4),
                    "tick": tick,
                    "coordinator": f"0x{coordinator:08X}",
                    "game_pid": game_pid,
                    "requested_course_index": course,
                    "selected_course_id_field_address": f"0x{coordinator + SELECTED_COURSE_ID_OFFSET:08X}",
                    "selected_course_id": selected_id,
                    "selected_course_id_raw_hex": selected_id_blob.hex() if selected_id_blob else None,
                    "xyz_pointer_field_address": f"0x{coordinator + XYZ_POINTER_OFFSET:08X}",
                    "xyz_pointer": f"0x{xyz_ptr:08X}" if xyz_ptr else None,
                    "yaw_pointer_field_address": f"0x{coordinator + YAW_POINTER_OFFSET:08X}",
                    "yaw_pointer": f"0x{yaw_ptr:08X}" if yaw_ptr else None,
                    "participant_count": participant_count,
                    "participant_map_field_address": f"0x{coordinator + PARTICIPANT_MAP_OFFSET:08X}",
                    "participant_flags_field_address": f"0x{coordinator + PARTICIPANT_FLAGS_OFFSET:08X}",
                    "participant_map_raw_hex": map_blob.hex() if map_blob else None,
                    "participant_flags_raw_hex": flags_blob.hex() if flags_blob else None,
                    **decode_start_configuration_sample(
                        coordinator, selector_blob, profile_index_blob, slot_map_blob),
                    "driver0_start_correction_80c_address": f"0x{player_car + 0x80C:08X}",
                    "driver0_start_correction_80c": player_start_correction,
                    "driver0_start_correction_80c_raw_hex": (
                        player_start_correction_blob.hex()
                        if player_start_correction_blob else None),
                    "participants": participants,
                    "renderer_global_address": f"0x{RENDERER_GLOBAL_ADDRESS:08X}",
                    "renderer_base_pointer": f"0x{renderer_base:08X}" if renderer_base else None,
                    "renderer_owner_address": f"0x{renderer_owner:08X}" if renderer_owner else None,
                    "view_object_address": f"0x{view_obj:08X}",
                    "view_matrix_1ac10_to_1ac2f": view_matrix,
                    "view_shift_1ac90_1ac97": view_shift,
                    "view_dimensions_xy_i32": (
                        list(struct.unpack("<2i", view_dimensions_blob))
                        if view_dimensions_blob else None),
                    "host_elapsed_since_wrapper_start_s": round(
                        time.monotonic() - wrapper_started_at, 4),
                    "host_elapsed_since_action_clock_start_s": round(
                        time.monotonic() - action_clock_started_at, 4),
                    "view_matrix_raw_hex": view_matrix_blob.hex() if view_matrix_blob else None,
                    "view_shift_raw_hex": view_shift_blob.hex() if view_shift_blob else None,
                    "start_xyz_raw_hex": xyz_blob.hex() if xyz_blob else None,
                    "start_yaw_raw_hex": yaw_blob.hex() if yaw_blob else None,
                    "slots": slots,
                }
                print(f"[{label}] first_observed_tick={tick} selected_course_id={selected_id} participants={participants}")
            if first_observed_active_sample and late_camera is None and time.monotonic() >= late_camera_target:
                late_camera = read_camera_sample(game_pid, coordinator)
                if late_camera is not None:
                    late_camera["host_elapsed_since_game_process_seen_s"] = round(
                        time.monotonic() - game_seen_at, 4)
                    late_camera["host_elapsed_since_wrapper_start_s"] = round(
                        time.monotonic() - wrapper_started_at, 4)
                    late_camera["host_elapsed_since_action_clock_start_s"] = round(
                        time.monotonic() - action_clock_started_at, 4)
                    late_camera["scheduled_capture_second"] = capture_sec
                    print(f"[{label}] late_camera_tick={late_camera['tick']} sample={late_camera}")
            # Preserve the scheduled screenshot too; this is a separate camera
            # sample and is not frame-locked to the sampled raster fields.
            scheduled_ppm = game_run_dir / f"picker-{capture_sec}s.ppm"
            if late_camera and scheduled_ppm.is_file():
                break
            time.sleep(0.01)
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=10)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()

    if first_observed_active_sample is None:
        raise RuntimeError(f"no active tick captured; see {log_path}")
    manifest = {
        "label": label,
        "course_index": course,
        "menu_route": route,
        "model_row": model_row,
        "start_click_runner_second": start_sec,
        "camera_capture_runner_second": capture_sec,
        "exe_sha256": "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af",
        "dat_sha256": "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4",
        "capture_method": "isolated Wine/Xvfb; process_vm_readv; first observed coordinator tick > 0 after coordinator scan; post-setup sample, not seed-time; no driving input",
        "wrapper_started_at_monotonic_s": wrapper_started_at,
        "action_clock_start_monotonic_s": action_clock_started_at,
        "first_observed_active_sample": first_observed_active_sample,
        "late_camera_sample": late_camera,
        "game_run_directory": str(game_run_dir) if game_run_dir else None,
        "runner_log": log_path.name,
    }
    out = outdir / f"{label}.json"
    out.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    # Copy artifacts from the exact run directory proven by process environ.
    for candidate in [game_run_dir / f"picker-{capture_sec}s.ppm",
                      game_run_dir / "screen.png"]:
        if candidate.is_file():
            dest = outdir / f"{label}-{candidate.name}"
            dest.write_bytes(candidate.read_bytes())
            print(f"[{label}] copied {candidate.name} -> {dest}")
    print(f"[{label}] wrote {out}")
    return manifest


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", type=Path, default=DEFAULT_ISO)
    parser.add_argument("--course", type=int, required=True, choices=range(35))
    parser.add_argument("--model-row", type=int, default=2, choices=range(8))
    parser.add_argument("--outdir", type=Path,
                        default=REPO / "analysis/raw/mcr10-start-grid")
    args = parser.parse_args()
    manifest = capture(args.course, args.model_row, args.iso, args.outdir)
    print(json.dumps(manifest, indent=2))
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
