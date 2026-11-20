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
import re
import shutil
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


def selector_change_sites_gdb(path: str | None) -> str:
    """Optional change detector: Python breakpoints (armed lazily when the mode
    dialog's modal pump starts, at 0x419159) that never stop the game and print
    the first site where the session selector (+0x3034, tracked from the
    0x418e43 write) differs from its last value. The site list is a file of
    hexadecimal addresses (env MCR10_EXTRA_SITES or the in-repo default path)."""
    if not path:
        return ""
    addrs = [int(raw, 16) for raw in Path(path).read_text(encoding="utf-8").split()]
    listing = ",".join(f"{a:#x}" for a in addrs)
    probes = []
    probe_file = Path(path).with_name("vcall-probes.txt")
    if probe_file.is_file():
        for line in probe_file.read_text(encoding="utf-8").splitlines():
            parts = line.split()
            if len(parts) == 3:
                probes.append((int(parts[0], 16), parts[1], int(parts[2], 16)))
    return (
        "python\n"
        "import gdb, time\n"
        f"VCALL_PROBES = {probes!r}\n"
        "class Mcr10ChangeSite(gdb.Breakpoint):\n"
        "    def stop(self):\n"
        "        ptr = int(gdb.parse_and_eval('$mcr_selptr')) & 0xffffffff\n"
        "        if ptr == 0:\n"
        "            return False\n"
        "        now = int(gdb.parse_and_eval('*(int*)%d' % ptr))\n"
        "        last = int(gdb.parse_and_eval('$mcr_last'))\n"
        "        if now != last:\n"
        "            pc = int(gdb.parse_and_eval('$pc')) & 0xffffffff\n"
        "            print('MCR10_SELECTOR_CHANGE pc=%#x old=%d new=%d ts=%.3f' % (pc, last, now, time.time()))\n"
        "            gdb.execute('set $mcr_last = %d' % now)\n"
        "        return False\n"
        "class Mcr10VcallProbe(gdb.Breakpoint):\n"
        "    def stop(self):\n"
        "        reg = int(gdb.parse_and_eval('$' + self.reg)) & 0xffffffff\n"
        "        target = int(gdb.parse_and_eval('*(unsigned int*)%d' % (reg + self.disp))) & 0xffffffff\n"
        "        esp = int(gdb.parse_and_eval('$esp')) & 0xffffffff\n"
        "        arg0 = int(gdb.parse_and_eval('*(unsigned int*)%d' % esp)) & 0xffffffff\n"
        "        sel = int(gdb.parse_and_eval('*(int*)%d' % (int(gdb.parse_and_eval('$mcr_selptr')) & 0xffffffff)))\n"
        "        print('MCR10_VCALL pc=%#x target=%#x this=%#x arg0=%#x selector=%d ts=%.3f' % (self.addr, target, int(gdb.parse_and_eval('$esi')) & 0xffffffff, arg0, sel, time.time()))\n"
        "        return False\n"
        "def mcr10_arm_change_sites():\n"
        f"    for a in [{listing}]:\n"
        "        Mcr10ChangeSite('*%#x' % a, internal=True)\n"
        "    for line in VCALL_PROBES:\n"
        "        addr, reg, disp = line\n"
        "        probe = Mcr10VcallProbe('*%#x' % addr, internal=True)\n"
        "        probe.reg = reg\n"
        "        probe.disp = disp\n"
        "        probe.addr = addr\n"
        "    print('MCR10_CHANGE_SITES_ARMED')\n"
        "end\n\n")


BODY_TRACE_FLAG = REPO / "analysis/raw/mcr10-start-grid/body-trace.flag"


def body_trace_gdb() -> str:
    """Optional B1 capture (FUN_00413700 return, VA 0x424278) of the first
    projected body: renderer matrices and the projected vertex records at the
    race start. Enabled when env MCR10_BODY_TRACE=1 or the in-repo flag file
    exists (the in-runner helper has no env passthrough)."""
    if os.environ.get("MCR10_BODY_TRACE") != "1" and not BODY_TRACE_FLAG.is_file():
        return ""
    return r"""
set $mcr10_body_hits = 0
break *0x424278
commands
  silent
  set $mcr10_body_hits = $mcr10_body_hits + 1
  set $b_node = (unsigned int)$edi
  set $b_ren = *(unsigned int*)($b_node + 0x14)
  printf "MCR10_BODY_B1 hit=%d visible=%u node=%#x renderer=%#x node_xy=%d,%d caller_offsets=%d,%d mode=%u bounds=%d,%d,%d,%d screen=%d,%d count=%d\n", $mcr10_body_hits, $al, $b_node, $b_ren, *(short*)($b_node+4), *(short*)($b_node+6), $ebx, $ebp, *(unsigned int*)($b_ren+0x174), *(int*)($b_ren+0x144), *(int*)($b_ren+0x148), *(int*)($b_ren+0x150), *(int*)($b_ren+0x154), *(int*)($b_ren+0x0c), *(int*)($b_ren+0x10), *(int*)($b_ren+0x48)
  printf "MCR10_BODY_MATRIX_244 "
  x/16wx $b_ren+0x244
  printf "MCR10_BODY_MATRIX_184 "
  x/16wx $b_ren+0x184
  printf "MCR10_BODY_MATRIX_1C4 "
  x/16wx $b_ren+0x1c4
  printf "MCR10_BODY_MATRIX_204 "
  x/16wx $b_ren+0x204
  printf "MCR10_BODY_RENDERER_280 "
  x/19wx $b_ren+0x280
  printf "MCR10_BODY_RENDERER_2D0 "
  x/12wx $b_ren+0x2d0
  printf "MCR10_BODY_VERTICES count=%d\n", *(int*)($b_ren+0x48)
  if $mcr10_body_hits <= 2 && *(int*)($b_ren+0x48) > 0 && *(int*)($b_ren+0x48) <= 512
    x/2100wx *(unsigned int*)($b_ren+0x40)
  end
  printf "MCR10_BODY_END hit=%d\n", $mcr10_body_hits
  if $mcr10_body_hits < 2
    continue
  end
end
"""


def seed_trace_gdb_commands(port: int) -> str:
    """Return bounded debugger commands for the actual start-seeding path.

    The breakpoints record the live selector at FUN_0041ac40 entry, each of
    its three distinct FUN_0041fce0 descriptor call boundaries, driver states
    after seeding/model correction, the shared setup join before later remaps,
    and the first FUN_004201b0 update before/after it runs. This must only be
    used with the repository's authorized isolated Wine runner.
    """
    sites_file = os.environ.get("MCR10_EXTRA_SITES")
    default_sites = REPO / "analysis/raw/mcr10-start-grid/selector-sites.txt"
    if not sites_file and default_sites.is_file():
        sites_file = str(default_sites)  # the in-runner helper has no env passthrough
    body = body_trace_gdb()
    extra_sites = selector_change_sites_gdb(sites_file) + body
    body_wait = 'continue\n' if body else ''
    return rf"""set pagination off
set confirm off
set debuginfod enabled off
set auto-load off
set print elements 0
set width 0
set height 0
set disassembly-flavor intel
target remote localhost:{port}
set $mcr10_dispatch_coordinator = 0
set $mcr_selptr = 0
set $mcr_last = 0
python
import gdb
class Mcr10SelectorWatch(gdb.Breakpoint):
    selector_address = 0
    def stop(self):
        pc = int(gdb.parse_and_eval("$pc")) & 0xffffffff
        value = int(gdb.parse_and_eval("*(int*)%d" % self.selector_address))
        print("MCR10_SELECTOR_WATCH pc=%#x new_value=%d address=%#x" % (pc, value, self.selector_address))
        return False
def mcr10_arm_change_sites():
    pass
def mcr10_arm_selector_watch():
    base = (int(gdb.parse_and_eval("$ebp")) & 0xffffffff) + 0x3034
    watch = Mcr10SelectorWatch("*(int*)%d" % base, gdb.BP_WATCHPOINT, gdb.WP_WRITE)
    watch.selector_address = base
    print("MCR10_SELECTOR_WATCH_ARMED address=%#x" % base)
end
set $mcr10_dispatch_selector = 0

define mcr10_dump_participants
  printf "MCR10_PARTICIPANTS count=%u course_resource=%u selector=%d profile=%d\n", *(unsigned int*)($mcr_coord+0x41000), *(unsigned int*)($mcr_coord+0x414b0), *(int*)($mcr_coord+0x3034), *(int*)($mcr_coord+0x33a4)
  printf "MCR10_PARTICIPANT_TO_DRIVER_MAP\n"
  x/8dw $mcr_coord+0x2b0bc
  printf "MCR10_DRIVER_FLAGS\n"
  x/8wx $mcr_coord+0x2af9c
end

define mcr10_dump_slot_map
  printf "MCR10_COORDINATOR_SLOT_MAP_337C\n"
  x/8dw $mcr_coord+0x337c
end

define mcr10_dump_seed_descriptor
  set $mcr_seed_descriptor = $arg0
  printf "MCR10_DRIVER_TO_START_SLOT_DESCRIPTOR pointer=%#x participant_count=%u driver_count=%u\n", $mcr_seed_descriptor, *(unsigned int*)($mcr_coord+0x41000), *(unsigned int*)($mcr_coord+0x40ffc)
  if $arg1 == 1
    x/1dw $mcr_seed_descriptor
  else
    x/8dw $mcr_seed_descriptor
  end
end

define mcr10_dump_course_starts
  set $mcr_xyz = *(unsigned int*)($mcr_coord+0x7cdc)
  set $mcr_yaw = *(unsigned int*)($mcr_coord+0x7ce0)
  printf "MCR10_COURSE_START_POINTERS xyz=%#x yaw=%#x resource=%u\n", $mcr_xyz, $mcr_yaw, *(unsigned int*)($mcr_coord+0x414b0)
  if $mcr_xyz != 0
    printf "MCR10_COURSE_START_XYZ_FLOAT32\n"
    x/24fw $mcr_xyz
  end
  if $mcr_yaw != 0
    printf "MCR10_COURSE_START_YAW_FLOAT32\n"
    x/8fw $mcr_yaw
  end
end

define mcr10_dump_drivers
  set $mcr_i = 0
  while $mcr_i < 8
    set $mcr_driver = $mcr_coord+0x234b8+$mcr_i*0xbb8
    printf "MCR10_DRIVER row=%d base=%#x xyz=(%.17g,%.17g,%.17g) yaw=%.17g camera_center_7dc=%.9g model_extent_80c=%.9g\n", $mcr_i, $mcr_driver, *(double*)($mcr_driver+0x6f8), *(double*)($mcr_driver+0x700), *(double*)($mcr_driver+0x708), *(double*)($mcr_driver+0x770), *(float*)($mcr_driver+0x7dc), *(float*)($mcr_driver+0x80c)
    printf "MCR10_DRIVER_CONTACT_REGION_RAW row=%d\n", $mcr_i
    x/16bx $mcr_driver+0x8b0
    printf "MCR10_DRIVER_GROUND_REGION_7A0 row=%d\n", $mcr_i
    x/16bx $mcr_driver+0x7a0
    x/1fw $mcr_driver+0x7b0
    set $mcr_i = $mcr_i+1
  end
end

define mcr10_dump_camera
  set $mcr_renderer_base = *(unsigned int*)0x0046f164
  if $mcr_renderer_base != 0
    set $mcr_renderer = $mcr_renderer_base+0xbfb8
    printf "MCR10_CAMERA_RENDERER_BASE=%#x owner=%#x\n", $mcr_renderer_base, $mcr_renderer
    printf "MCR10_CAMERA_ORIGIN_X_I32\n"
    x/8dw $mcr_renderer+0x3d8
    printf "MCR10_CAMERA_ORIGIN_Y_I32\n"
    x/8dw $mcr_renderer+0x3e8
    printf "MCR10_CAMERA_DELTA_X_I32\n"
    x/8dw $mcr_renderer+0x3b8
    printf "MCR10_CAMERA_DELTA_Y_I32\n"
    x/8dw $mcr_renderer+0x3c8
  else
    printf "MCR10_CAMERA_RENDERER_UNAVAILABLE\n"
  end
  printf "MCR10_CAMERA_VIEW_MATRIX_FLOAT32\n"
  x/8fw $mcr_coord+0x843c+0x1ac10
  printf "MCR10_CAMERA_VIEW_SHIFT_FLOAT32\n"
  x/2fw $mcr_coord+0x843c+0x1ac90
end

break *0x418e43
commands
  silent
  printf "MCR10_SELECTOR_WRITE pc=%#x selector_value=%d menu_config=%#x coordinator_ebp=%#x\\n", $pc, $ecx, $eax, $ebp
  python mcr10_arm_selector_watch()
  set $mcr_selptr = (unsigned int)$ebp + 0x3034
  set $mcr_last = (int)$ecx
  continue
end

break *0x422506
commands
  silent
  printf "MCR10_MODE_3_AFTER_FIRST_UPDATE_HELPER pc=%#x eax=%#x\\n", $pc, $eax
  continue
end

break *0x4229a0
commands
  silent
  printf "MCR10_MODE_3_SECOND_SEED_PASS pc=%#x\\n", $pc
  continue
end

break *0x4196e4
commands
  silent
  printf "MCR10_SELECTOR_BRACKET site=dialog_0041cd70 phase=before pc=%#x selector=%d session=%#x\\n", $pc, *(int*)((unsigned int)$ebp+0x3034), (unsigned int)$ebp
  continue
end

break *0x4196e9
commands
  silent
  printf "MCR10_SELECTOR_BRACKET site=dialog_0041cd70 phase=after pc=%#x selector=%d ret_eax=%d\\n", $pc, *(int*)((unsigned int)$ebp+0x3034), $eax
  continue
end

break *0x419150
commands
  silent
  printf "MCR10_SELECTOR_BRACKET site=call_0042e2b0 phase=before pc=%#x selector=%d session=%#x\\n", $pc, *(int*)((unsigned int)$esi+0x3034), (unsigned int)$esi
  continue
end

break *0x419155
commands
  silent
  printf "MCR10_SELECTOR_BRACKET site=call_0042e2b0 phase=after pc=%#x selector=%d ret_eax=%d\\n", $pc, *(int*)((unsigned int)$esi+0x3034), $eax
  continue
end

break *0x41aca0
commands
  silent
  printf "MCR10_SELECTOR_BRACKET site=FUN_0041eca0 phase=before pc=%#x selector=%d session=%#x\\n", $pc, *(int*)((unsigned int)$ebp+0x3034), (unsigned int)$ebp
  continue
end

break *0x41aca5
commands
  silent
  printf "MCR10_SELECTOR_BRACKET site=FUN_0041eca0 phase=after pc=%#x selector=%d ret_al=%d\\n", $pc, *(int*)((unsigned int)$ebp+0x3034), $eax & 0xff
  continue
end

break *0x419347
commands
  silent
  printf "MCR10_SELECTOR_BRACKET site=FUN_00419580 phase=before pc=%#x selector=%d session=%#x\\n", $pc, *(int*)((unsigned int)$esi+0x3034), (unsigned int)$esi
  continue
end

break *0x419159
commands
  silent
  printf "MCR10_SELECTOR_BRACKET site=ui_pump_00447a30 phase=before pc=%#x selector=%d session=%#x\\n", $pc, *(int*)((unsigned int)$esi+0x3034), (unsigned int)$esi
  python print("MCR10_TS_PUMP_BEFORE %.3f" % __import__("time").time())
  python mcr10_arm_change_sites()
  continue
end

break *0x41915e
commands
  silent
  printf "MCR10_SELECTOR_BRACKET site=ui_pump_00447a30 phase=after pc=%#x selector=%d ret_eax=%d\\n", $pc, *(int*)((unsigned int)$esi+0x3034), $eax
  continue
end

break *0x42eee5
commands
  silent
  printf "MCR10_SELECTOR_STORE pc=%#x store_address=%#x stored_value=%d old_value=%d dialog_this=%#x\\n", $pc, $ecx, $edx, *(int*)$ecx, $esi
  set $mcr_arg = *(unsigned int*)($esp+0x1834)
  set $mcr_ctl = *(unsigned int*)($mcr_arg+0x2c)
  printf "MCR10_SELECTOR_STORE_CONTEXT control_id=%#x radio_index=%d\\n", *(unsigned short*)($mcr_ctl+0x10), *(int*)($esp+0x10)
  continue
end

break *0x41aec8
commands
  silent
  set $mcr_coord = (unsigned int)$ebp
  set $mcr10_dispatch_coordinator = $mcr_coord
  set $mcr10_dispatch_selector = *(int*)($mcr_coord+0x3034)
  printf "MCR10_MODE_DISPATCH_ENTRY pc=%#x coordinator=%#x selector=%d course_resource=%u profile=%d\n", $pc, $mcr_coord, *(int*)($mcr_coord+0x3034), *(unsigned int*)($mcr_coord+0x414b0), *(int*)($mcr_coord+0x33a4)
  mcr10_dump_participants
  mcr10_dump_slot_map
  continue
end

break *0x421f8e
commands
  silent
  set $mcr_coord = $mcr10_dispatch_coordinator
  set $mcr_setup_descriptor = $eax
  printf "MCR10_COPY_BOUNDARY pc=%#x coordinator=%#x setup_descriptor=%#x sidecar=%#x selector_at_dispatch=%d profile=%d\n", $pc, $mcr_coord, $mcr_setup_descriptor, $mcr_setup_descriptor+0x370, $mcr10_dispatch_selector, *(int*)($mcr_coord+0x33a4)
  printf "MCR10_DRIVER_TO_START_SLOT_DESCRIPTOR_BEFORE_COPY_CONSUMPTION\n"
  x/8dw $mcr_setup_descriptor+0x370
  mcr10_dump_slot_map
  continue
end

break *0x422244
commands
  silent
  set $mcr_coord = $mcr10_dispatch_coordinator
  set $mcr_seed_descriptor = *(unsigned int*)($esp+4)
  printf "MCR10_MODE_1_5_6_SEED_CALL pc=%#x coordinator=%#x selector_at_dispatch=%d course_resource=%u descriptor_pointer=%#x\n", $pc, $mcr_coord, $mcr10_dispatch_selector, *(unsigned int*)($mcr_coord+0x414b0), $mcr_seed_descriptor
  mcr10_dump_seed_descriptor $mcr_seed_descriptor 8
  mcr10_dump_participants
  mcr10_dump_course_starts
  continue
end

break *0x422249
commands
  silent
  set $mcr_coord = $mcr10_dispatch_coordinator
  printf "MCR10_POST_SEED pc=%#x local_slot_map=%#x\n", $pc, $esp+0x20
  printf "MCR10_COPIED_DRIVER_TO_START_SLOT_DESCRIPTOR\n"
  x/8dw $esp+0x20
  mcr10_dump_participants
  mcr10_dump_course_starts
  mcr10_dump_drivers
  continue
end

break *0x4224bd
commands
  silent
  set $mcr_coord = $mcr10_dispatch_coordinator
  set $mcr_seed_descriptor = *(unsigned int*)($esp+4)
  printf "MCR10_MODE_3_SEED_CALL pc=%#x coordinator=%#x selector_at_dispatch=%d course_resource=%u descriptor_pointer=%#x\n", $pc, $mcr_coord, $mcr10_dispatch_selector, *(unsigned int*)($mcr_coord+0x414b0), $mcr_seed_descriptor
  mcr10_dump_seed_descriptor $mcr_seed_descriptor 1
  mcr10_dump_participants
  mcr10_dump_course_starts
  continue
end

break *0x4224c2
commands
  silent
  set $mcr_coord = $mcr10_dispatch_coordinator
  printf "MCR10_MODE_3_POST_SEED pc=%#x local_slot_map=%#x\n", $pc, $esp+0x18
  mcr10_dump_seed_descriptor $esp+0x18 1
  mcr10_dump_participants
  mcr10_dump_course_starts
  mcr10_dump_drivers
  mcr10_dump_camera
  continue
end

break *0x422cb8
commands
  silent
  set $mcr_coord = $mcr10_dispatch_coordinator
  set $mcr_seed_descriptor = *(unsigned int*)($esp+4)
  printf "MCR10_MODE_7_8_9_SEED_CALL pc=%#x coordinator=%#x selector_at_dispatch=%d course_resource=%u descriptor_pointer=%#x input_record_pointer=%#x\n", $pc, $mcr_coord, $mcr10_dispatch_selector, *(unsigned int*)($mcr_coord+0x414b0), $mcr_seed_descriptor, *(unsigned int*)$esp
  mcr10_dump_seed_descriptor $mcr_seed_descriptor 8
  mcr10_dump_participants
  mcr10_dump_course_starts
  continue
end

break *0x422cbd
commands
  silent
  set $mcr_coord = $mcr10_dispatch_coordinator
  printf "MCR10_MODE_7_8_9_POST_SEED pc=%#x local_slot_map=%#x\n", $pc, $esp+0x18
  mcr10_dump_seed_descriptor $esp+0x18 8
  mcr10_dump_participants
  mcr10_dump_course_starts
  mcr10_dump_drivers
  mcr10_dump_camera
  continue
end

break *0x41af9d
commands
  silent
  set $mcr_coord = $mcr10_dispatch_coordinator
  printf "MCR10_MODE_INITIALIZER_JOIN pc=%#x coordinator=%#x selector_at_dispatch=%d course_resource=%u\n", $pc, $mcr_coord, $mcr10_dispatch_selector, *(unsigned int*)($mcr_coord+0x414b0)
  mcr10_dump_participants
  mcr10_dump_slot_map
  mcr10_dump_camera
  continue
end

break *0x420063
commands
  silent
  set $mcr_coord = (unsigned int)$ebx
  set $mcr10_dispatch_coordinator = $mcr_coord
  set $mcr_driver = (unsigned int)$ebp
  set $mcr_row = ($mcr_driver-($mcr_coord+0x234b8))/0xbb8
  printf "MCR10_SEEDED_OBJECT coordinator=%#x selector_3034=%d course_resource_414b0=%u participants_41000=%u\\n", $mcr_coord, *(int*)($mcr_coord+0x3034), *(unsigned int*)($mcr_coord+0x414b0), *(unsigned int*)($mcr_coord+0x41000)
  printf "MCR10_PRE_MODEL_CORRECTION row=%d driver=%#x xyz=(%.17g,%.17g,%.17g) yaw=%.17g extent_80c=%.9g\n", $mcr_row, $mcr_driver, *(double*)($mcr_driver+0x6f8), *(double*)($mcr_driver+0x700), *(double*)($mcr_driver+0x708), *(double*)($mcr_driver+0x770), *(float*)($mcr_driver+0x80c)
  continue
end

break *0x42006a
commands
  silent
  set $mcr_coord = (unsigned int)$ebx
  set $mcr10_dispatch_coordinator = $mcr_coord
  set $mcr_driver = (unsigned int)$ebp
  set $mcr_row = ($mcr_driver-($mcr_coord+0x234b8))/0xbb8
  printf "MCR10_POST_MODEL_CORRECTION row=%d driver=%#x xyz=(%.17g,%.17g,%.17g) yaw=%.17g extent_80c=%.9g\n", $mcr_row, $mcr_driver, *(double*)($mcr_driver+0x6f8), *(double*)($mcr_driver+0x700), *(double*)($mcr_driver+0x708), *(double*)($mcr_driver+0x770), *(float*)($mcr_driver+0x80c)
  continue
end

break *0x4201b0
commands
  silent
  set $mcr_coord = $mcr10_dispatch_coordinator
  printf "MCR10_FIRST_UPDATE_PRE pc=%#x tick=%u\n", $pc, *(unsigned int*)($mcr_coord+0x16d4)
  mcr10_dump_drivers
  mcr10_dump_camera
  set $mcr10_first_update_return = *(unsigned int*)$esp
  tbreak *$mcr10_first_update_return
  continue
end

{extra_sites}info break
printf "MCR10_GDB_ARMED\n"
continue
printf "MCR10_FIRST_UPDATE_POST tick=%u\n", *(unsigned int*)($mcr_coord+0x16d4)
mcr10_dump_drivers
mcr10_dump_camera
{body_wait}detach
printf "MCR10_TRACE_COMPLETE=1\n"
quit
"""


def validate_seed_trace_output(output: str) -> list[str]:
    """Return required trace markers absent from a completed GDB log."""
    required = (
        "MCR10_GDB_ARMED",
        "MCR10_MODE_DISPATCH_ENTRY",
        "MCR10_MODE_INITIALIZER_JOIN",
        "MCR10_PRE_MODEL_CORRECTION",
        "MCR10_POST_MODEL_CORRECTION",
        "MCR10_FIRST_UPDATE_PRE",
        "MCR10_FIRST_UPDATE_POST",
        "MCR10_TRACE_COMPLETE=1",
    )
    missing = [marker for marker in required if marker not in output]
    branch_markers = (
        ("MCR10_MODE_1_5_6_SEED_CALL", "MCR10_POST_SEED"),
        ("MCR10_MODE_3_SEED_CALL", "MCR10_MODE_3_POST_SEED"),
        ("MCR10_MODE_7_8_9_SEED_CALL", "MCR10_MODE_7_8_9_POST_SEED"),
    )
    observed = [pair for pair in branch_markers if pair[0] in output]
    if not observed:
        missing.append("one branch-specific FUN_0041fce0 seed call")
    for _, post_seed in observed:
        if post_seed not in output:
            missing.append(post_seed)
    return missing


def wait_for_seed_trace_armed(
    runner_process: subprocess.Popen,
    run_dir: Path,
    timeout_sec: float = 25.0,
) -> None:
    """Wait for the in-runner GDB helper to arm all breakpoints."""
    log_path = run_dir / "mcr10-seed-boundary-gdb.log"
    helper_log_path = run_dir / "mcr10-seed-boundary-launch.log"
    deadline = time.monotonic() + timeout_sec
    while time.monotonic() < deadline:
        if runner_process.poll() is not None:
            detail = helper_log_path.read_text(encoding="utf-8", errors="replace") if helper_log_path.exists() else ""
            raise RuntimeError(
                f"runner exited before seed-boundary GDB armed; see "
                f"{helper_log_path}: {detail[-1200:]}"
            )
        try:
            output = log_path.read_text(encoding="utf-8", errors="replace")
        except OSError:
            output = ""
        try:
            helper_output = helper_log_path.read_text(encoding="utf-8", errors="replace")
        except OSError:
            helper_output = ""
        if "MCR10_TRACE_HELPER_ERROR=" in helper_output:
            raise RuntimeError(
                f"in-runner seed-boundary helper failed; see "
                f"{helper_log_path}: {helper_output[-1200:]}"
            )
        if "MCR10_GDB_ARMED" in output:
            expected_breakpoints = (
                "41aec8", "421f8e", "422244", "422249", "4224bd",
                "4224c2", "422cb8", "422cbd", "41af9d", "420063",
                "42006a", "4201b0",
            )
            missing = [address for address in expected_breakpoints
                       if address not in output.lower()]
            if missing:
                raise RuntimeError(
                    f"seed-boundary GDB did not resolve breakpoints {missing}; "
                    f"see {log_path}"
                )
            return
        time.sleep(0.05)
    detail = helper_log_path.read_text(encoding="utf-8", errors="replace") if helper_log_path.exists() else ""
    raise TimeoutError(
        f"in-runner seed-boundary GDB did not arm within {timeout_sec:g}s; "
        f"see {helper_log_path}: {detail[-1200:]}"
    )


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


def build_clicks(course: int, model_row: int,
                 skip_zeitfahren: bool = False) -> tuple[list[str], int, list[dict[str, int | str]]]:
    # These state-gated times were established by isolated captures: the old
    # sec15 Return missed the trailer window; sec60 Return reaches the main
    # menu; checkpoints then navigate through the car/course selectors.
    cmd: list[str] = ["--key-hold-after", "60", "Return", "100"]
    route: list[dict[str, int | str]] = [
        {"runner_second": 60, "action": "dismiss-trailer", "key": "Return"},
    ]
    for sec, x, y, action in [
        (76, 82, 110, "single-player"),
        (80, 82, 110, "single-player"),
        (86, 82, 398, "game-mode-selection"),
        (94, 530, 410, "Zeitfahren"),
        (100, 443, 449, "vehicle-selection"),
    ]:
        if skip_zeitfahren and action == "Zeitfahren":
            continue  # control route: leave the default radio selected
        cmd += ["--click-after", str(sec), str(x), str(y)]
        route.append({"runner_second": sec, "action": action, "x": x, "y": y})
    last_model_click = 100
    for index in range(model_row):
        last_model_click = 110 + index * 3
        cmd += ["--click-after", str(last_model_click), "530", "373"]
        route.append({"runner_second": last_model_click,
                      "action": "select-model-row", "model_row": index + 1,
                      "x": 530, "y": 373})
    enter_course_sec = max(120, last_model_click + 7 if model_row else 120)
    cmd += ["--click-after", str(enter_course_sec), "438", "432"]
    route.append({"runner_second": enter_course_sec,
                  "action": "enter-course-selector", "x": 438, "y": 432})

    sec = enter_course_sec + 6  # selector is visible four seconds after entry
    if course:
        for _ in range(course // 5):
            cmd += ["--click-after", str(sec), "580", "238"]
            route.append({"runner_second": sec, "action": ">>",
                          "x": 580, "y": 238})
            sec += 2
        for _ in range(course % 5):
            cmd += ["--click-after", str(sec), "513", "238"]
            route.append({"runner_second": sec, "action": ">",
                          "x": 513, "y": 238})
            sec += 2
    start_sec = max(enter_course_sec + 12, sec + 6)
    cmd += ["--click-after", str(start_sec), "443", "449"]
    route.append({"runner_second": start_sec,
                  "action": "confirm-start", "x": 443, "y": 449})
    return cmd, start_sec, route


def capture(course: int, model_row: int, iso: Path, outdir: Path,
            trace_seed_boundary: bool = True,
            trace_after_override: int | None = None,
            skip_zeitfahren: bool = False) -> dict:
    outdir.mkdir(parents=True, exist_ok=True)
    label = f"mcr10-start-course-{course:02d}-model-{model_row}"
    clicks, start_sec, route = build_clicks(course, model_row, skip_zeitfahren)
    capture_sec = start_sec + 8
    timeout_sec = capture_sec + 3
    cmd = ["bash", str(RUNNER), *clicks]
    trace_after = (trace_after_override if trace_after_override is not None
                   else max(1, start_sec - 30))
    if trace_seed_boundary:
        cmd += ["--trace-mcr10-seed-boundary-after", str(trace_after)]
    cmd += ["--capture-at", str(capture_sec), str(iso)]
    env = os.environ.copy()
    env["MCR03_TIMEOUT_SECONDS"] = str(timeout_sec)
    env["MCR03_CAPTURE_DELAY_SECONDS"] = str(capture_sec)
    env["MCR03_CAPTURE_SCREEN"] = "1"
    env["MCR09_INPUT_SEQUENCE"] = "0"
    if trace_seed_boundary and (
        shutil.which("gdb") is None or shutil.which("winedbg") is None
    ):
        raise RuntimeError(
            "gdb and winedbg are required for the seed-boundary trace; "
            "refusing to launch an uninstrumented original-runtime capture"
        )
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
    wine_pid = None
    wine_process_line = None
    debugger_port = None
    trace_log_path = outdir / f"{label}-seed-boundary-gdb.log"
    trace_command_sha256 = None
    trace_run_log_path = None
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
        if trace_seed_boundary:
            trace_run_log_path = game_run_dir / "mcr10-seed-boundary-gdb.log"
            wait_for_seed_trace_armed(
                proc, game_run_dir, timeout_sec=trace_after + 24)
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

    if trace_seed_boundary:
        if trace_run_log_path is None or not trace_run_log_path.is_file():
            raise RuntimeError(
                f"in-runner seed-boundary GDB log is missing; see {game_run_dir}"
            )
        trace_output = trace_run_log_path.read_text(
            encoding="utf-8", errors="replace")
        missing = validate_seed_trace_output(trace_output)
        metadata_path = game_run_dir / "mcr10-seed-boundary-metadata.json"
        if not metadata_path.is_file():
            raise RuntimeError(
                f"in-runner seed-boundary metadata is missing; see {game_run_dir}"
            )
        trace_metadata = json.loads(metadata_path.read_text(encoding="utf-8"))
        if trace_metadata.get("status") != "complete" or missing:
            raise RuntimeError(
                "in-runner seed-boundary trace incomplete "
                f"(status={trace_metadata.get('status')}, missing={missing}, "
                f"error={trace_metadata.get('error')}); see {game_run_dir}"
            )
        trace_command_sha256 = trace_metadata.get("gdb_command_sha256")
        wine_pid = trace_metadata.get("winedbg_process_id")
        wine_process_line = trace_metadata.get("winedbg_process_line")
        debugger_port = trace_metadata.get("gdb_remote_port")
        for source in (
            trace_run_log_path,
            game_run_dir / "mcr10-seed-boundary-launch.log",
            metadata_path,
        ):
            if source.is_file():
                shutil.copyfile(source, outdir / f"{label}-{source.name}")

    if first_observed_active_sample is None:
        raise RuntimeError(f"no active tick captured; see {log_path}")
    manifest = {
        "label": label,
        "course_index": course,
        "menu_route": route,
        "requested_game_mode": "Zeitfahren",
        "model_row": model_row,
        "start_click_runner_second": start_sec,
        "camera_capture_runner_second": capture_sec,
        "exe_sha256": "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af",
        "dat_sha256": "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4",
        "capture_method": (
            "isolated Wine/Xvfb; in-runner WineDbg GDB-remote breakpoints at the start-slot copy, "
            "post-FUN_0041fce0 seed, setup return, and first update, plus "
            "process_vm_readv post-setup samples; no driving input"
            if trace_seed_boundary else
            "isolated Wine/Xvfb; process_vm_readv; first observed coordinator "
            "tick > 0 after coordinator scan; post-setup sample, not seed-time; "
            "no driving input"
        ),
        "seed_boundary_trace": ({
            "status": "complete",
            "gdb_log": trace_log_path.name,
            "gdb_command_sha256": trace_command_sha256,
            "winedbg_process_id": wine_pid,
            "winedbg_process_line": wine_process_line,
            "gdb_remote_port": debugger_port,
            "required_markers_missing": [],
        } if trace_seed_boundary else {
            "status": "disabled",
            "required_markers_missing": None,
        }),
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
    parser.add_argument(
        "--skip-zeitfahren", action="store_true",
        help="control route: do not click the Zeitfahren radio (default mode)",
    )
    parser.add_argument(
        "--trace-after", type=int, default=None,
        help="runner second at which the GDB helper attaches (default: start-30)",
    )
    parser.add_argument(
        "--no-seed-boundary-trace", action="store_true",
        help="use legacy passive polling only; does not resolve the copied slot descriptor",
    )
    args = parser.parse_args()
    manifest = capture(args.course, args.model_row, args.iso, args.outdir,
                       trace_seed_boundary=not args.no_seed_boundary_trace,
                       trace_after_override=args.trace_after,
                       skip_zeitfahren=args.skip_zeitfahren)
    print(json.dumps(manifest, indent=2))
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
