#!/usr/bin/env python3
"""Capture a gated map call, DirectDraw transfer calls, and Flip via WineDbg."""
from __future__ import annotations

import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import shutil
import socket
import subprocess
import sys
import time


FUNCTION_ENTRY = 0x0044C0C0
# FUN_004215c0 calls FUN_00423c50 at VA 0x421880 with the render target and
# word pitch. This is a scene-render callsite, not a DirectDraw Lock call.
SCENE_RENDER_CALL_SITE = 0x00421880
# FUN_004215c0 calls FUN_00441650 at 0x42190e and resumes here after the
# wrapper's IDirectDrawSurface::Flip call at vtable offset 0x2c.
DIRECTDRAW_FLIP_RETURN_SITE = 0x00421913
# In the pinned executable, FUN_00423c50 calls FUN_00413700 at 0x424273,
# returns at 0x424278, then conditionally calls FUN_004137a0 at 0x4242c8.
PROJECTED_BODY_RETURN_SITE = 0x00424278
PROJECTED_FACE_CALL_SITE = 0x004242C8
# Surface wrappers call DirectDraw BltFast/Blt at these pinned-build sites.
# These breakpoints are armed only after the gated map-helper entry.
DIRECTDRAW_BLTFAST_CALL_SITE = 0x00441B8B
# In canonical Asphalt Duell SHA-256
# 75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af, the
# indirect vtable call at 0x441b8b is three bytes long; 0x441b8e is its
# immediate HRESULT return site.
DIRECTDRAW_BLTFAST_RETURN_SITE = 0x00441B8E
DIRECTDRAW_BLT_CALL_SITE = 0x00441E39
# Directly read from [ESP] at the canonical-build call entry in the previous
# row-0 runtime sample. The return-site breakpoint is confirmed again on each
# run before its output buffers are sampled.
CALL_RETURN_SITE = 0x00423EA0
# The caller invokes FUN_00413a10 immediately after the map helper returns;
# this is the instruction following that call in the canonical build.
POST_PROJECTED_FACE_RETURN_SITE = 0x00423EBA
# FUN_00413df0 dispatches textured polygons to FUN_004142e0. The sample
# breakpoint is immediately before the indexed texture-byte read; the store
# breakpoint is immediately after the resulting RGB565 word is written.
TEXTURED_FACE_ENTRY = 0x004142E0
TEXTURED_FACE_SAMPLE_SITE = 0x0041480A
TEXTURED_FACE_STORE_RETURN_SITE = 0x0041481C
# FUN_004137a0 calls the native mode-dependent resolve at 0x4138bd and resumes
# at 0x4138c2. These sites bound one sampled face through its final target.
NATIVE_RESOLVE_ENTRY = 0x00414D00
NATIVE_RESOLVE_RETURN_SITE = 0x004138C2
RETURN_ROW_SLOTS = 32
MAX_RETURN_RECORD_BYTES = RETURN_ROW_SLOTS * 0x180 * 2
GAME_NAME = "asphaltduell.exe"


def load_race_gate_helpers():
    gate_path = Path(__file__).with_name("mcr03-x11-key.py")
    spec = importlib.util.spec_from_file_location("mcr03_x11_key_gate", gate_path)
    if spec is None or spec.loader is None:
        raise RuntimeError("could not load the isolated race-start gate")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def run_command(command: list[str], timeout_seconds: float) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        command,
        check=False,
        capture_output=True,
        text=True,
        timeout=timeout_seconds,
    )


def find_game_wpid(winedbg: str) -> tuple[str, str]:
    result = run_command([winedbg, "--command", "info proc"], 15)
    listing = result.stdout + result.stderr
    print("MCR06_WINE_PROCESS_LIST_BEGIN")
    print(listing.rstrip())
    print("MCR06_WINE_PROCESS_LIST_END")
    if result.returncode != 0:
        raise RuntimeError(f"winedbg info proc failed with exit {result.returncode}")

    for line in listing.splitlines():
        if GAME_NAME not in line.lower():
            continue
        match = re.search(r"(?<![A-Za-z0-9])(?:0x)?([0-9a-fA-F]{4,8})(?![A-Za-z0-9])", line)
        if match:
            return match.group(1), line.strip()

    lines = listing.splitlines()
    unnamed_children = []
    for index, line in enumerate(lines[:-1]):
        if "explorer.exe" not in line.lower():
            continue
        child = lines[index + 1]
        if "\\_ ''" not in child:
            continue
        match = re.match(r"\s*([0-9a-fA-F]{4,8})\b", child)
        if match:
            unnamed_children.append((match.group(1), child.strip()))
    if len(unnamed_children) == 1:
        wpid, line = unnamed_children[0]
        return wpid, f"{line} [only unnamed explorer child; attach candidate]"
    raise RuntimeError(
        "winedbg info proc did not name AsphaltDuell.exe or expose one unique "
        "unnamed explorer child"
    )


def wait_for_surface_hint(run_dir: Path, timeout_seconds: float) -> dict[str, object] | None:
    hint_path = run_dir / "map-call-mode1-surface-hint.json"
    deadline = time.monotonic() + timeout_seconds
    while time.monotonic() < deadline:
        if hint_path.is_file():
            try:
                hint = json.loads(hint_path.read_text(encoding="utf-8"))
            except (OSError, json.JSONDecodeError):
                time.sleep(0.1)
                continue
            width = hint.get("surface_width")
            height = hint.get("surface_height")
            byte_count = hint.get("byte_count")
            pointer = hint.get("surface_pointer")
            renderer = hint.get("renderer_address")
            try:
                pointer_value = int(pointer, 16)
                renderer_value = int(renderer, 16)
            except (TypeError, ValueError):
                return None
            if (
                hint.get("schema") == "mcr06-paused-mode1-surface-hint.v1"
                and isinstance(width, int)
                and isinstance(height, int)
                and isinstance(byte_count, int)
                and 0 < width <= 2048
                and 0 < height <= 2048
                and byte_count == width * height * 2
                and byte_count <= 4 * 1024 * 1024
                and 0x10000 <= pointer_value < 0x4000000
                and 0x10000 <= renderer_value < 0x4000000
            ):
                return hint
            return None
        time.sleep(0.1)
    return None


def projected_face_target_dump(stage: str, path: Path) -> str:
    """Capture the bounded helper rectangle in the renderer target candidate."""
    prefix = f"mcr06_{stage.lower()}"
    target = f"${prefix}_target"
    pitch = f"${prefix}_pitch"
    height = f"${prefix}_height"
    mode = f"${prefix}_mode"
    x0 = f"${prefix}_x0"
    y0 = f"${prefix}_y0"
    x1 = f"${prefix}_x1"
    y1 = f"${prefix}_y1"
    width = f"${prefix}_width"
    rows = f"${prefix}_rows"
    start = f"${prefix}_start"
    end = f"${prefix}_end"
    byte_count = f"${prefix}_bytes"
    marker = f"MCR06_PROJECTED_FACE_TARGET_{stage}"
    return f'''set {target} = *(unsigned int *)($mcr06_object_renderer + 0x104)
set {pitch} = *(unsigned int *)($mcr06_object_renderer + 0x108)
set {height} = *(unsigned int *)($mcr06_object_renderer + 0x290)
set {mode} = *(unsigned int *)($mcr06_object_renderer + 0x100)
set {x0} = *(int *)$mcr06_rect
set {y0} = *(int *)($mcr06_rect + 4)
set {x1} = *(int *)($mcr06_rect + 8)
set {y1} = *(int *)($mcr06_rect + 12)
set {width} = {x1} - {x0}
set {rows} = {y1} - {y0}
set {start} = {target} + (({y0} * {pitch} + {x0}) * 2)
set {end} = {target} + ((({y1} - 1) * {pitch} + {x1}) * 2)
set {byte_count} = {end} - {start}
printf "{marker} pointer=%#x pitch_words=%u row_limit=%u mode=%u region_xyxy=%d,%d,%d,%d region_width=%u region_height=%u bytes=%u\\n", {target}, {pitch}, {height}, {mode}, {x0}, {y0}, {x1}, {y1}, {width}, {rows}, {byte_count}
if {target} >= 0x10000 && {target} + {height} * {pitch} * 2 <= 0x4000000 && {pitch} > 0 && {pitch} <= 2048 && {height} > 0 && {height} <= 2048 && {width} > 0 && {width} <= 1024 && {rows} > 0 && {rows} <= 1024 && {x0} >= 0 && {x1} <= {pitch} && {y0} >= 0 && {y1} <= {height} && {start} >= {target} && {end} > {start} && {byte_count} <= 4194304
dump binary memory {path} {start} {end}
printf "{marker}_DUMP=passed bytes=%u\\n", {byte_count}
else
printf "{marker}_DUMP=layout_outside_bound\\n"
end
'''


def textured_face_trace_breakpoints(
    target_screen_xy: tuple[int, int] | None = None,
) -> str:
    """Trace one submitted textured face through a texel and resolve pixel."""
    if target_screen_xy is not None:
        target_x, target_y = target_screen_xy
        if not (0 <= target_x < 640 and 0 <= target_y < 480):
            raise ValueError("texture target must be inside the 640x480 game viewport")
    commands = r'''set $mcr06_face_probe_renderer = 0
set $mcr06_face_probe_record = 0
set $mcr06_face_probe_index = -1
set $mcr06_face_probe_texel = 0
set $mcr06_face_probe_output = 0
set $mcr06_face_probe_output_word = 0
set $mcr06_face_probe_resolve_active = 0
set $mcr06_face_probe_target_enabled = 0
set $mcr06_face_probe_target_found = 0
set $mcr06_face_probe_target_buffer = 0
set $mcr06_face_probe_target_pitch = 0
set $mcr06_face_probe_target_height = 0
set $mcr06_face_probe_target_origin_x = 0
set $mcr06_face_probe_target_origin_y = 0
break *0x4142e0
commands 8
silent
if $ecx == $mcr06_object_renderer && $ecx >= 0x10000 && $ecx + 0x2a8 <= 0x4000000
set $mcr06_candidate_face = *(unsigned int *)($esp + 4)
set $mcr06_candidate_face_table = *(unsigned int *)($ecx + 0x3c)
set $mcr06_candidate_face_count = *(unsigned int *)($ecx + 0x44)
set $mcr06_candidate_vertex_table = *(unsigned int *)($ecx + 0x40)
set $mcr06_candidate_vertex_count = *(unsigned int *)($ecx + 0x48)
if $mcr06_candidate_face_table >= 0x10000 && $mcr06_candidate_face_count > 0 && $mcr06_candidate_face_count <= 4096 && $mcr06_candidate_face_table + $mcr06_candidate_face_count * 0x34 <= 0x4000000 && $mcr06_candidate_face >= $mcr06_candidate_face_table && $mcr06_candidate_face < $mcr06_candidate_face_table + $mcr06_candidate_face_count * 0x34 && ($mcr06_candidate_face - $mcr06_candidate_face_table) % 0x34 == 0 && $mcr06_candidate_vertex_table >= 0x10000 && $mcr06_candidate_vertex_count > 0 && $mcr06_candidate_vertex_count <= 65536 && $mcr06_candidate_vertex_table + $mcr06_candidate_vertex_count * 0x1c <= 0x4000000
set $mcr06_face_probe_renderer = $ecx
set $mcr06_face_probe_record = $mcr06_candidate_face
set $mcr06_face_probe_index = ($mcr06_candidate_face - $mcr06_candidate_face_table) / 0x34
set $mcr06_face_probe_target_buffer = *(unsigned int *)($ecx + 0x14c)
set $mcr06_face_probe_target_pitch = *(unsigned int *)($ecx + 0x28c)
set $mcr06_face_probe_target_height = *(unsigned int *)($ecx + 0x154)
set $mcr06_face_probe_target_origin_x = *(int *)($ecx + 0x144)
set $mcr06_face_probe_target_origin_y = *(int *)($ecx + 0x148)
set $mcr06_candidate_corners = *(signed char *)($mcr06_candidate_face + 0x2b)
set $mcr06_candidate_selector = *(signed char *)($mcr06_candidate_face + 0x2c)
set $mcr06_candidate_corner0 = *(unsigned int *)$mcr06_candidate_face
set $mcr06_candidate_corner1 = *(unsigned int *)($mcr06_candidate_face + 4)
set $mcr06_candidate_corner2 = *(unsigned int *)($mcr06_candidate_face + 8)
set $mcr06_candidate_corner3 = *(unsigned int *)($mcr06_candidate_face + 12)
set $mcr06_candidate_texture_table = *(unsigned int *)($ecx + 0x50)
set $mcr06_candidate_descriptor = $mcr06_candidate_texture_table + $mcr06_candidate_selector * 0x18
printf "MCR06_TEXTURE_FACE_ENTRY renderer=%#x face=%#x face_table=%#x face_index=%u face_count=%u face_stride=52 vertex_table=%#x vertex_count=%u corner_count=%d selector=%d face_byte_2d=%u component_group=%u mode=%u scratch=%#x scratch_pitch_words=%u directdraw_target=%#x directdraw_pitch_words=%u\n", $mcr06_face_probe_renderer, $mcr06_candidate_face, $mcr06_candidate_face_table, $mcr06_face_probe_index, $mcr06_candidate_face_count, $mcr06_candidate_vertex_table, $mcr06_candidate_vertex_count, $mcr06_candidate_corners, $mcr06_candidate_selector, *(unsigned char *)($mcr06_candidate_face + 0x2d), *(unsigned char *)($mcr06_candidate_face + 0x31), *(unsigned int *)($ecx + 0x174), *(unsigned int *)($ecx + 0x14c), *(unsigned int *)($ecx + 0x28c), *(unsigned int *)($ecx + 0x104), *(unsigned int *)($ecx + 0x108)
if $mcr06_candidate_selector >= 0 && $mcr06_candidate_selector < 64 && $mcr06_candidate_corners >= 3 && $mcr06_candidate_corners <= 4 && $mcr06_candidate_descriptor >= 0x10000 && $mcr06_candidate_descriptor + 0x18 <= 0x4000000
printf "MCR06_TEXTURE_FACE_DESCRIPTOR address=%#x width=%u height=%u field_08=%#x field_0c=%u sample_pointer=%#x field_14=%u\n", $mcr06_candidate_descriptor, *(unsigned int *)$mcr06_candidate_descriptor, *(unsigned int *)($mcr06_candidate_descriptor + 4), *(unsigned int *)($mcr06_candidate_descriptor + 8), *(unsigned char *)($mcr06_candidate_descriptor + 0xc), *(unsigned int *)($mcr06_candidate_descriptor + 0x10), *(unsigned int *)($mcr06_candidate_descriptor + 0x14)
printf "MCR06_TEXTURE_FACE_UV uv0=%d,%d uv1=%d,%d uv2=%d,%d uv3=%d,%d\n", *(short *)($mcr06_candidate_face + 0x14), *(short *)($mcr06_candidate_face + 0x16), *(short *)($mcr06_candidate_face + 0x18), *(short *)($mcr06_candidate_face + 0x1a), *(short *)($mcr06_candidate_face + 0x1c), *(short *)($mcr06_candidate_face + 0x1e), *(short *)($mcr06_candidate_face + 0x20), *(short *)($mcr06_candidate_face + 0x22)
if $mcr06_candidate_corner0 >= $mcr06_candidate_vertex_table && $mcr06_candidate_corner0 + 0x1c <= $mcr06_candidate_vertex_table + $mcr06_candidate_vertex_count * 0x1c && ($mcr06_candidate_corner0 - $mcr06_candidate_vertex_table) % 0x1c == 0
printf "MCR06_TEXTURE_FACE_CORNER corner=0 live_vertex_index=%u vertex=%#x x_field_0c=%d y_short_field_18=%d\n", ($mcr06_candidate_corner0 - $mcr06_candidate_vertex_table) / 0x1c, $mcr06_candidate_corner0, *(int *)($mcr06_candidate_corner0 + 0xc), *(short *)($mcr06_candidate_corner0 + 0x18)
end
if $mcr06_candidate_corner1 >= $mcr06_candidate_vertex_table && $mcr06_candidate_corner1 + 0x1c <= $mcr06_candidate_vertex_table + $mcr06_candidate_vertex_count * 0x1c && ($mcr06_candidate_corner1 - $mcr06_candidate_vertex_table) % 0x1c == 0
printf "MCR06_TEXTURE_FACE_CORNER corner=1 live_vertex_index=%u vertex=%#x x_field_0c=%d y_short_field_18=%d\n", ($mcr06_candidate_corner1 - $mcr06_candidate_vertex_table) / 0x1c, $mcr06_candidate_corner1, *(int *)($mcr06_candidate_corner1 + 0xc), *(short *)($mcr06_candidate_corner1 + 0x18)
end
if $mcr06_candidate_corner2 >= $mcr06_candidate_vertex_table && $mcr06_candidate_corner2 + 0x1c <= $mcr06_candidate_vertex_table + $mcr06_candidate_vertex_count * 0x1c && ($mcr06_candidate_corner2 - $mcr06_candidate_vertex_table) % 0x1c == 0
printf "MCR06_TEXTURE_FACE_CORNER corner=2 live_vertex_index=%u vertex=%#x x_field_0c=%d y_short_field_18=%d\n", ($mcr06_candidate_corner2 - $mcr06_candidate_vertex_table) / 0x1c, $mcr06_candidate_corner2, *(int *)($mcr06_candidate_corner2 + 0xc), *(short *)($mcr06_candidate_corner2 + 0x18)
end
if $mcr06_candidate_corners == 4 && $mcr06_candidate_corner3 >= $mcr06_candidate_vertex_table && $mcr06_candidate_corner3 + 0x1c <= $mcr06_candidate_vertex_table + $mcr06_candidate_vertex_count * 0x1c && ($mcr06_candidate_corner3 - $mcr06_candidate_vertex_table) % 0x1c == 0
printf "MCR06_TEXTURE_FACE_CORNER corner=3 live_vertex_index=%u vertex=%#x x_field_0c=%d y_short_field_18=%d\n", ($mcr06_candidate_corner3 - $mcr06_candidate_vertex_table) / 0x1c, $mcr06_candidate_corner3, *(int *)($mcr06_candidate_corner3 + 0xc), *(short *)($mcr06_candidate_corner3 + 0x18)
end
if $mcr06_face_probe_target_enabled == 0
condition 9 *(unsigned int *)($esp + 0x110) == $mcr06_face_probe_record
disable 8
enable 9
else
condition 9 *(unsigned int *)($esp + 0x110) >= $mcr06_candidate_face_table && *(unsigned int *)($esp + 0x110) < $mcr06_candidate_face_table + $mcr06_candidate_face_count * 0x34 && (*(unsigned int *)($esp + 0x110) - $mcr06_candidate_face_table) % 0x34 == 0 && $mcr06_face_probe_target_buffer >= 0x10000 && $mcr06_face_probe_target_pitch > 0 && $mcr06_face_probe_target_pitch <= 2048 && $mcr06_face_probe_target_height > 0 && $mcr06_face_probe_target_height <= 2048 && *(unsigned int *)($esp + 0x28) >= $mcr06_face_probe_target_buffer && *(unsigned int *)($esp + 0x28) < $mcr06_face_probe_target_buffer + $mcr06_face_probe_target_pitch * $mcr06_face_probe_target_height * 2 && $mcr06_face_probe_target_origin_y + ((*(unsigned int *)($esp + 0x28) - $mcr06_face_probe_target_buffer) / ($mcr06_face_probe_target_pitch * 2)) == $mcr06_texture_target_y && $mcr06_face_probe_target_origin_x + (((*(unsigned int *)($esp + 0x28) - $mcr06_face_probe_target_buffer) % ($mcr06_face_probe_target_pitch * 2)) / 4) == $mcr06_texture_target_x
disable 8
enable 9
end
else
printf "MCR06_TEXTURE_FACE_ENTRY=selector_or_corner_layout_unresolved face=%#x selector=%d corner_count=%d\n", $mcr06_candidate_face, $mcr06_candidate_selector, $mcr06_candidate_corners
end
else
printf "MCR06_TEXTURE_FACE_ENTRY=face_outside_validated_tables renderer=%#x face=%#x face_table=%#x vertex_table=%#x\n", $ecx, $mcr06_candidate_face, $mcr06_candidate_face_table, $mcr06_candidate_vertex_table
end
end
continue
end
disable 8
break *0x41480a
commands 9
silent
set $mcr06_face_probe_sample_pointer = $edx
set $mcr06_face_probe_sample_offset = $ecx
set $mcr06_face_probe_texel = *(unsigned char *)($edx + $ecx)
set $mcr06_face_probe_output = *(unsigned int *)($esp + 0x28)
if $mcr06_face_probe_target_enabled
set $mcr06_candidate_face = *(unsigned int *)($esp + 0x110)
set $mcr06_face_probe_record = $mcr06_candidate_face
set $mcr06_face_probe_index = ($mcr06_candidate_face - $mcr06_candidate_face_table) / 0x34
set $mcr06_candidate_corners = *(signed char *)($mcr06_candidate_face + 0x2b)
set $mcr06_candidate_selector = *(signed char *)($mcr06_candidate_face + 0x2c)
set $mcr06_candidate_corner0 = *(unsigned int *)$mcr06_candidate_face
set $mcr06_candidate_corner1 = *(unsigned int *)($mcr06_candidate_face + 4)
set $mcr06_candidate_corner2 = *(unsigned int *)($mcr06_candidate_face + 8)
set $mcr06_candidate_corner3 = *(unsigned int *)($mcr06_candidate_face + 12)
set $mcr06_candidate_descriptor = $mcr06_candidate_texture_table + $mcr06_candidate_selector * 0x18
set $mcr06_face_probe_target_offset = $mcr06_face_probe_output - $mcr06_face_probe_target_buffer
set $mcr06_face_probe_target_scratch_x = ($mcr06_face_probe_target_offset % ($mcr06_face_probe_target_pitch * 2)) / 2
set $mcr06_face_probe_target_scratch_y = $mcr06_face_probe_target_offset / ($mcr06_face_probe_target_pitch * 2)
set $mcr06_face_probe_target_screen_x = $mcr06_face_probe_target_origin_x + $mcr06_face_probe_target_scratch_x / 2
set $mcr06_face_probe_target_screen_y = $mcr06_face_probe_target_origin_y + $mcr06_face_probe_target_scratch_y
set $mcr06_face_probe_target_found = 1
printf "MCR06_TEXTURE_FACE_TARGET_MATCH screen_x=%d screen_y=%d scratch_x=%u scratch_y=%u renderer=%#x face=%#x face_index=%u output_pointer=%#x\n", $mcr06_face_probe_target_screen_x, $mcr06_face_probe_target_screen_y, $mcr06_face_probe_target_scratch_x, $mcr06_face_probe_target_scratch_y, $mcr06_face_probe_renderer, $mcr06_face_probe_record, $mcr06_face_probe_index, $mcr06_face_probe_output
printf "MCR06_TEXTURE_FACE_ENTRY renderer=%#x face=%#x face_table=%#x face_index=%u face_count=%u face_stride=52 vertex_table=%#x vertex_count=%u corner_count=%d selector=%d face_byte_2d=%u component_group=%u mode=%u scratch=%#x scratch_pitch_words=%u directdraw_target=%#x directdraw_pitch_words=%u\n", $mcr06_face_probe_renderer, $mcr06_candidate_face, $mcr06_candidate_face_table, $mcr06_face_probe_index, $mcr06_candidate_face_count, $mcr06_candidate_vertex_table, $mcr06_candidate_vertex_count, $mcr06_candidate_corners, $mcr06_candidate_selector, *(unsigned char *)($mcr06_candidate_face + 0x2d), *(unsigned char *)($mcr06_candidate_face + 0x31), *(unsigned int *)($mcr06_face_probe_renderer + 0x174), *(unsigned int *)($mcr06_face_probe_renderer + 0x14c), *(unsigned int *)($mcr06_face_probe_renderer + 0x28c), *(unsigned int *)($mcr06_face_probe_renderer + 0x104), *(unsigned int *)($mcr06_face_probe_renderer + 0x108)
if $mcr06_candidate_selector >= 0 && $mcr06_candidate_selector < 64 && $mcr06_candidate_corners >= 3 && $mcr06_candidate_corners <= 4 && $mcr06_candidate_descriptor >= 0x10000 && $mcr06_candidate_descriptor + 0x18 <= 0x4000000
printf "MCR06_TEXTURE_FACE_DESCRIPTOR address=%#x width=%u height=%u field_08=%#x field_0c=%u sample_pointer=%#x field_14=%u\n", $mcr06_candidate_descriptor, *(unsigned int *)$mcr06_candidate_descriptor, *(unsigned int *)($mcr06_candidate_descriptor + 4), *(unsigned int *)($mcr06_candidate_descriptor + 8), *(unsigned char *)($mcr06_candidate_descriptor + 0xc), *(unsigned int *)($mcr06_candidate_descriptor + 0x10), *(unsigned int *)($mcr06_candidate_descriptor + 0x14)
printf "MCR06_TEXTURE_FACE_UV uv0=%d,%d uv1=%d,%d uv2=%d,%d uv3=%d,%d\n", *(short *)($mcr06_candidate_face + 0x14), *(short *)($mcr06_candidate_face + 0x16), *(short *)($mcr06_candidate_face + 0x18), *(short *)($mcr06_candidate_face + 0x1a), *(short *)($mcr06_candidate_face + 0x1c), *(short *)($mcr06_candidate_face + 0x1e), *(short *)($mcr06_candidate_face + 0x20), *(short *)($mcr06_candidate_face + 0x22)
if $mcr06_candidate_corner0 >= $mcr06_candidate_vertex_table && $mcr06_candidate_corner0 + 0x1c <= $mcr06_candidate_vertex_table + $mcr06_candidate_vertex_count * 0x1c && ($mcr06_candidate_corner0 - $mcr06_candidate_vertex_table) % 0x1c == 0
printf "MCR06_TEXTURE_FACE_CORNER corner=0 live_vertex_index=%u vertex=%#x x_field_0c=%d y_short_field_18=%d\n", ($mcr06_candidate_corner0 - $mcr06_candidate_vertex_table) / 0x1c, $mcr06_candidate_corner0, *(int *)($mcr06_candidate_corner0 + 0xc), *(short *)($mcr06_candidate_corner0 + 0x18)
end
if $mcr06_candidate_corner1 >= $mcr06_candidate_vertex_table && $mcr06_candidate_corner1 + 0x1c <= $mcr06_candidate_vertex_table + $mcr06_candidate_vertex_count * 0x1c && ($mcr06_candidate_corner1 - $mcr06_candidate_vertex_table) % 0x1c == 0
printf "MCR06_TEXTURE_FACE_CORNER corner=1 live_vertex_index=%u vertex=%#x x_field_0c=%d y_short_field_18=%d\n", ($mcr06_candidate_corner1 - $mcr06_candidate_vertex_table) / 0x1c, $mcr06_candidate_corner1, *(int *)($mcr06_candidate_corner1 + 0xc), *(short *)($mcr06_candidate_corner1 + 0x18)
end
if $mcr06_candidate_corner2 >= $mcr06_candidate_vertex_table && $mcr06_candidate_corner2 + 0x1c <= $mcr06_candidate_vertex_table + $mcr06_candidate_vertex_count * 0x1c && ($mcr06_candidate_corner2 - $mcr06_candidate_vertex_table) % 0x1c == 0
printf "MCR06_TEXTURE_FACE_CORNER corner=2 live_vertex_index=%u vertex=%#x x_field_0c=%d y_short_field_18=%d\n", ($mcr06_candidate_corner2 - $mcr06_candidate_vertex_table) / 0x1c, $mcr06_candidate_corner2, *(int *)($mcr06_candidate_corner2 + 0xc), *(short *)($mcr06_candidate_corner2 + 0x18)
end
if $mcr06_candidate_corners == 4 && $mcr06_candidate_corner3 >= $mcr06_candidate_vertex_table && $mcr06_candidate_corner3 + 0x1c <= $mcr06_candidate_vertex_table + $mcr06_candidate_vertex_count * 0x1c && ($mcr06_candidate_corner3 - $mcr06_candidate_vertex_table) % 0x1c == 0
printf "MCR06_TEXTURE_FACE_CORNER corner=3 live_vertex_index=%u vertex=%#x x_field_0c=%d y_short_field_18=%d\n", ($mcr06_candidate_corner3 - $mcr06_candidate_vertex_table) / 0x1c, $mcr06_candidate_corner3, *(int *)($mcr06_candidate_corner3 + 0xc), *(short *)($mcr06_candidate_corner3 + 0x18)
end
else
printf "MCR06_TEXTURE_FACE_ENTRY=selector_or_corner_layout_unresolved face=%#x selector=%d corner_count=%d\n", $mcr06_candidate_face, $mcr06_candidate_selector, $mcr06_candidate_corners
end
disable 8
end
set $mcr06_face_probe_palette = *(unsigned int *)($esp + 0x78)
set $mcr06_face_probe_palette_word = *(unsigned short *)($mcr06_face_probe_palette + $mcr06_face_probe_texel * 2)
set $mcr06_face_probe_uv_accumulator = $esi
set $mcr06_face_probe_uv_step = $ebp
printf "MCR06_TEXTURE_SAMPLE face=%#x face_index=%u uv_accumulator=%#x uv_step=%#x sample_pointer=%#x sample_offset=%u sample_byte=%u palette_pointer=%#x palette_word=%#x output_pointer=%#x\n", $mcr06_face_probe_record, $mcr06_face_probe_index, $mcr06_face_probe_uv_accumulator, $mcr06_face_probe_uv_step, $mcr06_face_probe_sample_pointer, $mcr06_face_probe_sample_offset, $mcr06_face_probe_texel, $mcr06_face_probe_palette, $mcr06_face_probe_palette_word, $mcr06_face_probe_output
disable 9
enable 10
continue
end
disable 9
break *0x41481c
commands 10
silent
set $mcr06_face_probe_output_word = *(unsigned short *)$ecx
set $mcr06_face_probe_scratch_base = *(unsigned int *)($mcr06_face_probe_renderer + 0x14c)
set $mcr06_face_probe_scratch_pitch = *(unsigned int *)($mcr06_face_probe_renderer + 0x28c)
set $mcr06_face_probe_scratch_width = *(unsigned int *)($mcr06_face_probe_renderer + 0x150)
set $mcr06_face_probe_scratch_height = *(unsigned int *)($mcr06_face_probe_renderer + 0x154)
printf "MCR06_TEXTURE_PIXEL_STORE renderer=%#x face=%#x face_index=%u sample_byte=%u sample_offset=%u palette_word=%#x output_pointer=%#x output_word=%#x scratch=%#x scratch_pitch_words=%u scratch_width=%u scratch_height=%u directdraw_target=%#x directdraw_pitch_words=%u mode=%u\n", $mcr06_face_probe_renderer, $mcr06_face_probe_record, $mcr06_face_probe_index, $mcr06_face_probe_texel, $mcr06_face_probe_sample_offset, $mcr06_face_probe_palette_word, $ecx, $mcr06_face_probe_output_word, $mcr06_face_probe_scratch_base, $mcr06_face_probe_scratch_pitch, $mcr06_face_probe_scratch_width, $mcr06_face_probe_scratch_height, *(unsigned int *)($mcr06_face_probe_renderer + 0x104), *(unsigned int *)($mcr06_face_probe_renderer + 0x108), *(unsigned int *)($mcr06_face_probe_renderer + 0x174)
if $mcr06_face_probe_scratch_pitch > 0 && $ecx >= $mcr06_face_probe_scratch_base && $ecx < $mcr06_face_probe_scratch_base + $mcr06_face_probe_scratch_pitch * $mcr06_face_probe_scratch_height * 2
set $mcr06_face_probe_scratch_byte_offset = $ecx - $mcr06_face_probe_scratch_base
set $mcr06_face_probe_scratch_row = $mcr06_face_probe_scratch_byte_offset / ($mcr06_face_probe_scratch_pitch * 2)
set $mcr06_face_probe_scratch_column = ($mcr06_face_probe_scratch_byte_offset % ($mcr06_face_probe_scratch_pitch * 2)) / 2
printf "MCR06_TEXTURE_PIXEL_COORD face_index=%u scratch_x=%u scratch_y=%u sample_store_matches_palette=%u\n", $mcr06_face_probe_index, $mcr06_face_probe_scratch_column, $mcr06_face_probe_scratch_row, $mcr06_face_probe_output_word == $mcr06_face_probe_palette_word
end
disable 10
enable 11
continue
end
disable 10
break *0x414d00
commands 11
silent
if $ecx == $mcr06_face_probe_renderer && *(unsigned int *)$esp == 0x4138c2
set $mcr06_resolve_mode = *(unsigned int *)($ecx + 0x174)
set $mcr06_resolve_source = *(unsigned int *)($ecx + 0x14c)
set $mcr06_resolve_source_pitch = *(unsigned int *)($ecx + 0x28c)
set $mcr06_resolve_source_width = *(unsigned int *)($ecx + 0x150)
set $mcr06_resolve_source_height = *(unsigned int *)($ecx + 0x154)
set $mcr06_resolve_target = *(unsigned int *)($ecx + 0x104)
set $mcr06_resolve_target_pitch = *(unsigned int *)($ecx + 0x108)
set $mcr06_resolve_origin_x = *(int *)($ecx + 0x144)
set $mcr06_resolve_origin_y = *(int *)($ecx + 0x148)
printf "MCR06_TEXTURE_RESOLVE_ENTRY renderer=%#x mode=%u source=%#x source_pitch_words=%u source_width=%u source_height=%u target=%#x target_pitch_words=%u origin_x=%d origin_y=%d target_matches_scene_render_target=%u\n", $ecx, $mcr06_resolve_mode, $mcr06_resolve_source, $mcr06_resolve_source_pitch, $mcr06_resolve_source_width, $mcr06_resolve_source_height, $mcr06_resolve_target, $mcr06_resolve_target_pitch, $mcr06_resolve_origin_x, $mcr06_resolve_origin_y, $mcr06_resolve_target == $mcr06_scene_target_pointer
if $mcr06_resolve_mode == 1 && $mcr06_resolve_source_pitch > 0 && $mcr06_resolve_target_pitch > 0 && $mcr06_face_probe_output >= $mcr06_resolve_source && $mcr06_face_probe_output < $mcr06_resolve_source + $mcr06_resolve_source_pitch * $mcr06_resolve_source_height * 2 && $mcr06_resolve_target >= 0x10000 && $mcr06_resolve_target + 640 * 480 * 2 <= 0x4000000
set $mcr06_resolve_output_offset = $mcr06_face_probe_output - $mcr06_resolve_source
set $mcr06_resolve_source_y = $mcr06_resolve_output_offset / ($mcr06_resolve_source_pitch * 2)
set $mcr06_resolve_source_x = ($mcr06_resolve_output_offset % ($mcr06_resolve_source_pitch * 2)) / 2
set $mcr06_resolve_pair_x = $mcr06_resolve_source_x & 0xfffffffe
set $mcr06_resolve_dest_x = $mcr06_resolve_origin_x + $mcr06_resolve_source_x / 2
set $mcr06_resolve_dest_y = $mcr06_resolve_origin_y + $mcr06_resolve_source_y
set $mcr06_resolve_source_pair_address = $mcr06_resolve_source + (($mcr06_resolve_source_y * $mcr06_resolve_source_pitch + $mcr06_resolve_pair_x) * 2)
set $mcr06_resolve_target_address = $mcr06_resolve_target + (($mcr06_resolve_dest_y * $mcr06_resolve_target_pitch + $mcr06_resolve_dest_x) * 2)
set $mcr06_resolve_source_a = *(unsigned short *)$mcr06_resolve_source_pair_address
set $mcr06_resolve_source_b = *(unsigned short *)($mcr06_resolve_source_pair_address + 2)
set $mcr06_resolve_target_before = *(unsigned short *)$mcr06_resolve_target_address
if $mcr06_resolve_source_a == 0
set $mcr06_resolve_source_a = $mcr06_resolve_target_before
end
if $mcr06_resolve_source_b == 0
set $mcr06_resolve_source_b = $mcr06_resolve_target_before
end
set $mcr06_resolve_expected = (((($mcr06_resolve_source_a & 0xf800) + ($mcr06_resolve_source_b & 0xf800)) >> 1) & 0xf800) | (((($mcr06_resolve_source_a & 0x07e0) + ($mcr06_resolve_source_b & 0x07e0)) >> 1) & 0x07e0) | (((($mcr06_resolve_source_a & 0x001f) + ($mcr06_resolve_source_b & 0x001f)) >> 1) & 0x001f)
set $mcr06_resolve_sample_survived = *(unsigned short *)$mcr06_face_probe_output == $mcr06_face_probe_output_word
printf "MCR06_TEXTURE_RESOLVE_PIXEL_PENDING face_index=%u source_x=%u source_y=%u destination_x=%d destination_y=%d face_store_survived=%u source_pair_a=%#x source_pair_b=%#x target_before=%#x expected_rgb565=%#x target_address=%#x\n", $mcr06_face_probe_index, $mcr06_resolve_source_x, $mcr06_resolve_source_y, $mcr06_resolve_dest_x, $mcr06_resolve_dest_y, $mcr06_resolve_sample_survived, $mcr06_resolve_source_a, $mcr06_resolve_source_b, $mcr06_resolve_target_before, $mcr06_resolve_expected, $mcr06_resolve_target_address
set $mcr06_face_probe_resolve_active = 1
enable 12
disable 11
else
printf "MCR06_TEXTURE_RESOLVE_PIXEL_PENDING=outside_mode1_pixel_bounds mode=%u sample_output=%#x source=%#x source_pitch=%u target=%#x target_pitch=%u\n", $mcr06_resolve_mode, $mcr06_face_probe_output, $mcr06_resolve_source, $mcr06_resolve_source_pitch, $mcr06_resolve_target, $mcr06_resolve_target_pitch
disable 11
end
end
continue
end
disable 11
break *0x4138c2
commands 12
silent
if $mcr06_face_probe_resolve_active
set $mcr06_resolve_target_after = *(unsigned short *)$mcr06_resolve_target_address
printf "MCR06_TEXTURE_RESOLVE_PIXEL_RETURN face_index=%u target_address=%#x target_before=%#x expected_rgb565=%#x target_after=%#x expected_matches=%u face_store_survived=%u\n", $mcr06_face_probe_index, $mcr06_resolve_target_address, $mcr06_resolve_target_before, $mcr06_resolve_expected, $mcr06_resolve_target_after, $mcr06_resolve_target_after == $mcr06_resolve_expected, $mcr06_resolve_sample_survived
set $mcr06_face_probe_resolve_active = 0
disable 12
end
continue
end
disable 12
'''
    if target_screen_xy is None:
        return commands

    target_x, target_y = target_screen_xy
    commands = commands.replace(
        "set $mcr06_face_probe_target_origin_y = 0\n",
        "set $mcr06_face_probe_target_origin_y = 0\n"
        f"set $mcr06_texture_target_x = {target_x}\n"
        f"set $mcr06_texture_target_y = {target_y}\n"
        "set $mcr06_face_probe_target_enabled = 1\n",
        1,
    )
    face_setup, sample_trace = commands.split("break *0x41480a", 1)
    filtered = []
    for line in face_setup.splitlines():
        if line.startswith('printf "MCR06_TEXTURE_FACE_ENTRY') or line.startswith(
            'printf "MCR06_TEXTURE_FACE_DESCRIPTOR '
        ) or line.startswith('printf "MCR06_TEXTURE_FACE_UV '):
            filtered.extend(("if $mcr06_face_probe_target_enabled == 0", line, "end"))
        elif line.startswith('printf "MCR06_TEXTURE_FACE_CORNER '):
            filtered.extend(("if $mcr06_face_probe_target_enabled == 0", line, "end"))
        else:
            filtered.append(line)
    return "\n".join(filtered) + "\nbreak *0x41480a" + sample_trace


def scene_queue_dump_commands(scene_target_dump_path: Path) -> str:
    """Capture bounded scene-queue nodes and their generic mesh tables."""
    commands = [
        # FUN_00423c50 receives the subobject at root + 0x843c, while the
        # course object is at root + 0x44c0. Keep this adjustment explicit so
        # these pointers are not accidentally compared as if they shared a
        # base.
        "set $mcr07_course_candidate = $mcr06_scene_caller_this - 0x3f7c",
        "set $mcr07_course_vertices = 0",
        "set $mcr07_course_faces = 0",
        "set $mcr07_course_vertex_count = 0",
        "set $mcr07_course_face_count = 0",
        "set $mcr07_course_cell_records = 0",
        "set $mcr07_course_cell_record_count = 0",
        "if $mcr06_scene_caller_this >= 0x10000 && $mcr06_scene_caller_this + 0x83f4 <= 0x4000000",
        "set $mcr07_course_vertices = *(unsigned int *)($mcr07_course_candidate + 0x3850)",
        "set $mcr07_course_faces = *(unsigned int *)($mcr07_course_candidate + 0x3854)",
        "set $mcr07_course_vertex_count = *(unsigned int *)($mcr07_course_candidate + 0x3f2c)",
        "set $mcr07_course_face_count = *(unsigned int *)($mcr07_course_candidate + 0x3f30)",
        "set $mcr07_course_cell_records = *(unsigned int *)($mcr07_course_candidate + 0x3e98)",
        "set $mcr07_course_cell_record_count = *(unsigned int *)($mcr07_course_candidate + 0x3f50)",
        'printf "MCR07_COURSE_OBJECT_CANDIDATE scene_context=%#x selector_state_raw=%#x object=%#x vertices=%#x vertex_count=%u faces=%#x face_count=%u cell_records=%#x cell_record_count=%u\\n", $mcr06_scene_caller_this, *(unsigned int *)($mcr06_scene_caller_this + 0x3d674), $mcr07_course_candidate, $mcr07_course_vertices, $mcr07_course_vertex_count, $mcr07_course_faces, $mcr07_course_face_count, $mcr07_course_cell_records, $mcr07_course_cell_record_count',
        "else",
        'printf "MCR07_COURSE_OBJECT_CANDIDATE=outside_bound scene=%#x\\n", $mcr06_scene_caller_this',
        "end",
        "set $mcr07_scene_target_byte_count = $mcr06_scene_target_pitch_words * 480 * 2",
        "if $mcr06_scene_target_pointer >= 0x10000 && $mcr06_scene_target_pitch_words > 0 && $mcr06_scene_target_pitch_words <= 2048 && $mcr07_scene_target_byte_count <= 4194304 && $mcr06_scene_target_pointer + $mcr07_scene_target_byte_count <= 0x4000000",
        f"dump binary memory {scene_target_dump_path} $mcr06_scene_target_pointer ($mcr06_scene_target_pointer + $mcr07_scene_target_byte_count)",
        'printf "MCR07_SCENE_TARGET_DUMP=passed pointer=%#x pitch_words=%u rows=480 bytes=%u\\n", $mcr06_scene_target_pointer, $mcr06_scene_target_pitch_words, $mcr07_scene_target_byte_count',
        "else",
        'printf "MCR07_SCENE_TARGET_DUMP=outside_bound pointer=%#x pitch_words=%u bytes=%u\\n", $mcr06_scene_target_pointer, $mcr06_scene_target_pitch_words, $mcr07_scene_target_byte_count',
        "end",
        "if $mcr06_scene_caller_this >= 0x10000 && $mcr06_scene_caller_this + 0x1ac10 <= 0x4000000",
    ]

    for queue_id, (queue_name, offset) in enumerate(
        (
            ("depth_sorted", 0x1AC04),
            ("unflagged", 0x1AC0C),
            ("list_1ac08", 0x1AC08),
        )
    ):
        head = f"$mcr07_q{queue_id}_head"
        count = f"$mcr07_q{queue_id}_count"
        commands.extend(
            (
                f"set {head} = *(unsigned int *)($mcr06_scene_caller_this + 0x{offset:x})",
                f"set {count} = 0",
                f'printf "MCR07_SCENE_QUEUE_BEGIN queue={queue_name} head=%#x\\n", {head}',
            )
        )
        for _ in range(64):
            commands.extend(
                (
                    f"if {head} != 0",
                    f"if {head} >= 0x10000 && {head} + 0x18 <= 0x4000000",
                    f"set $mcr07_node = {head}",
                    "set $mcr07_next = *(unsigned int *)($mcr07_node + 0x10)",
                    "set $mcr07_type = *(unsigned char *)($mcr07_node + 0x0d)",
                    "set $mcr07_group = *(unsigned char *)($mcr07_node + 0x0c)",
                    "set $mcr07_renderer = *(unsigned int *)($mcr07_node + 0x14)",
                    f'printf "MCR07_SCENE_QUEUE_ITEM queue={queue_name} index=%u node=%#x next=%#x type=%u group=%u x=%d y=%d z=%d angles=%u,%u,%u renderer=%#x\\n", {count}, $mcr07_node, $mcr07_next, $mcr07_type, $mcr07_group, *(short *)($mcr07_node + 4), *(short *)($mcr07_node + 6), *(short *)($mcr07_node + 8), *(unsigned short *)($mcr07_node + 0x18), *(unsigned short *)($mcr07_node + 0x1a), *(unsigned short *)($mcr07_node + 0x1c), $mcr07_renderer',
                    "if $mcr07_type == 0 && $mcr07_renderer >= 0x10000 && $mcr07_renderer + 0x10c <= 0x4000000",
                    "set $mcr07_render_faces = *(unsigned int *)($mcr07_renderer + 0x3c)",
                    "set $mcr07_render_vertices = *(unsigned int *)($mcr07_renderer + 0x40)",
                    "set $mcr07_render_face_count = *(unsigned int *)($mcr07_renderer + 0x44)",
                    "set $mcr07_render_vertex_count = *(unsigned int *)($mcr07_renderer + 0x48)",
                    f'printf "MCR07_SCENE_MESH queue={queue_name} index=%u renderer=%#x mode=%u face_table=%#x face_count=%u face_stride=52 vertex_table=%#x vertex_count=%u vertex_stride=28 texture_table=%#x target=%#x target_pitch_words=%u matches_course_vertices=%u matches_course_faces=%u\\n", {count}, $mcr07_renderer, *(unsigned int *)($mcr07_renderer + 0x100), $mcr07_render_faces, $mcr07_render_face_count, $mcr07_render_vertices, $mcr07_render_vertex_count, *(unsigned int *)($mcr07_renderer + 0x50), *(unsigned int *)($mcr07_renderer + 0x104), *(unsigned int *)($mcr07_renderer + 0x108), $mcr07_render_vertices == $mcr07_course_vertices, $mcr07_render_faces == $mcr07_course_faces',
                    "end",
                    f"set {head} = $mcr07_next",
                    f"set {count} = {count} + 1",
                    "else",
                    f'printf "MCR07_SCENE_QUEUE_ITEM queue={queue_name} index=%u pointer_outside_bound=%#x\\n", {count}, {head}',
                    f"set {head} = 0",
                    "end",
                    "end",
                )
            )
        commands.extend(
            (
                f"if {head} != 0",
                f'printf "MCR07_SCENE_QUEUE_TRUNCATED queue={queue_name} limit=64 next=%#x\\n", {head}',
                "end",
                f'printf "MCR07_SCENE_QUEUE_END queue={queue_name} count=%u\\n", {count}',
            )
        )
    commands.extend(
        (
            "else",
            'printf "MCR07_SCENE_QUEUES=owner_outside_bound scene=%#x\\n", $mcr06_scene_caller_this',
            "end",
        )
    )
    return "\n".join(commands) + "\n"


def scene_array_snapshot_gdb_commands(port: int, run_dir: Path) -> str:
    """Capture the five projected scene arrays at the generic render boundary."""
    arrays = (
        ("type0", 0x0A54, 0xDEDC, 0x2C),
        ("type1", 0x1B84, 0xDEE0, 0x1C),
        ("type2", 0x88E4, 0xDEE4, 0x1C),
        ("type3", 0x91A4, 0xDEE8, 0x28),
        ("type4", 0xD024, 0xDEEC, 0x1C),
    )
    commands = [
        "set pagination off",
        "set confirm off",
        f"target remote localhost:{port}",
        "handle SIGSEGV nostop noprint nopass",
        "set $mcr07_scene_array_failures = 0",
        "break *0x421880",
        "commands 1",
        "silent",
        "set $mcr06_scene_caller_this = $ecx",
        "set $mcr06_scene_target_pointer = *(unsigned int *)$esp",
        "set $mcr06_scene_target_pitch_words = *(unsigned int *)($esp + 4)",
        "if $mcr06_scene_caller_this >= 0x10000 && $mcr06_scene_caller_this + 0xdef0 <= 0x4000000",
        'printf "MCR07_SCENE_ARRAY_CALLSITE scene=%#x target=%#x pitch_words=%u\\n", $mcr06_scene_caller_this, $mcr06_scene_target_pointer, $mcr06_scene_target_pitch_words',
    ]
    for category, base_offset, count_offset, stride in arrays:
        count = f"$mcr07_{category}_count"
        copied = f"$mcr07_{category}_copied"
        base = f"$mcr07_{category}_base"
        artifact = run_dir / f"mcr07-scene-array-{category}.bin"
        commands.extend(
            (
                f"set {count} = *(int *)($mcr06_scene_caller_this + 0x{count_offset:x})",
                f"set {copied} = 0",
                f"set {base} = $mcr06_scene_caller_this + 0x{base_offset:x}",
                f"if {count} >= 0 && {count} <= 4096",
                f"set {copied} = {count}",
                f"if {copied} > 256",
                f"set {copied} = 256",
                "end",
                f"if {base} >= 0x10000 && {base} + {copied} * 0x{stride:x} <= 0x4000000",
                f"if {copied} > 0",
                f"dump binary memory {artifact} {base} ({base} + {copied} * 0x{stride:x})",
                "end",
                f'printf "MCR07_SCENE_ARRAY_CAPTURE category={category} status=passed count=%d copied=%d stride={stride} truncated=%u\\n", {count}, {copied}, ({count} > {copied})',
                "else",
                f'printf "MCR07_SCENE_ARRAY_CAPTURE category={category} status=outside_bound count=%d copied=%d stride={stride}\\n", {count}, {copied}',
                "set $mcr07_scene_array_failures = $mcr07_scene_array_failures + 1",
                "end",
                "else",
                f'printf "MCR07_SCENE_ARRAY_CAPTURE category={category} status=invalid_count count=%d stride={stride}\\n", {count}',
                "set $mcr07_scene_array_failures = $mcr07_scene_array_failures + 1",
                "end",
            )
        )
    commands.extend(
        (
            "if $mcr07_scene_array_failures == 0",
            'printf "MCR07_SCENE_ARRAY_SNAPSHOT=passed scene=%#x\\n", $mcr06_scene_caller_this',
            "else",
            'printf "MCR07_SCENE_ARRAY_SNAPSHOT=partial scene=%#x failures=%u\\n", $mcr06_scene_caller_this, $mcr07_scene_array_failures',
            "end",
            "else",
            'printf "MCR07_SCENE_ARRAY_SNAPSHOT=outside_bound scene=%#x\\n", $mcr06_scene_caller_this',
            "end",
            "disable 1",
            "detach",
            "quit",
            "end",
            "continue",
        )
    )
    return "\n".join(commands) + "\n"



def scene_composition_snapshot_gdb_commands(port: int, run_dir: Path) -> str:
    """Capture A1 view and projected vehicle state plus its composed frame."""
    arrays = (
        ("type0", 0x0A54, 0xDEDC, 0x2C),
        ("type1", 0x1B84, 0xDEE0, 0x1C),
        ("type2", 0x88E4, 0xDEE4, 0x1C),
        ("type3", 0x91A4, 0xDEE8, 0x28),
        ("type4", 0xD024, 0xDEEC, 0x1C),
    )
    view_matrix_path = run_dir / "mcr08-scene-view-matrix-f32.bin"
    view_offset_path = run_dir / "mcr08-scene-view-offset-f32.bin"
    object_matrix_paths = {
        offset: run_dir / f"mcr08-vehicle-matrix-{offset:x}-f32.bin"
        for offset in (0x184, 0x1C4, 0x204, 0x244)
    }
    composed_frame_path = run_dir / "mcr08-composed-frame.ppm"
    commands = [
        "set pagination off",
        "set confirm off",
        f"target remote localhost:{port}",
        "handle SIGSEGV nostop noprint nopass",
        "set $mcr07_scene_array_failures = 0",
        "set $mcr08_scene_snapshot_done = 0",
        "set $mcr08_vehicle_transform_done = 0",
        "set $mcr08_vehicle_renderer = 0",
        "break *0x421880",
        "commands 1",
        "silent",
        "set $mcr06_scene_caller_this = $ecx",
        "set $mcr06_scene_target_pointer = *(unsigned int *)$esp",
        "set $mcr06_scene_target_pitch_words = *(unsigned int *)($esp + 4)",
        "if $mcr06_scene_caller_this >= 0x10000 && $mcr06_scene_caller_this + 0xdef0 <= 0x4000000",
        'printf "MCR07_SCENE_ARRAY_CALLSITE scene=%#x target=%#x pitch_words=%u\\n", $mcr06_scene_caller_this, $mcr06_scene_target_pointer, $mcr06_scene_target_pitch_words',
        'printf "MCR08_SCENE_RENDER_ARGS scene=%#x args=%#x,%#x,%#x,%#x,%#x,%#x,%#x,%#x\\n", $mcr06_scene_caller_this, *(unsigned int *)$esp, *(unsigned int *)($esp + 4), *(unsigned int *)($esp + 8), *(unsigned int *)($esp + 12), *(unsigned int *)($esp + 16), *(unsigned int *)($esp + 20), *(unsigned int *)($esp + 24), *(unsigned int *)($esp + 28)',
        f"dump binary memory {view_matrix_path} $mcr06_scene_caller_this+0x1ac10 $mcr06_scene_caller_this+0x1ac30",
        f"dump binary memory {view_offset_path} $mcr06_scene_caller_this+0x1ac90 $mcr06_scene_caller_this+0x1ac98",
        'printf "MCR08_SCENE_VIEW scene=%#x matrix_bits=%#x,%#x,%#x,%#x,%#x,%#x,%#x,%#x offset_bits=%#x,%#x tile_state_3808_380c=%#x,%#x\\n", $mcr06_scene_caller_this, *(unsigned int *)($mcr06_scene_caller_this + 0x1ac10), *(unsigned int *)($mcr06_scene_caller_this + 0x1ac14), *(unsigned int *)($mcr06_scene_caller_this + 0x1ac18), *(unsigned int *)($mcr06_scene_caller_this + 0x1ac1c), *(unsigned int *)($mcr06_scene_caller_this + 0x1ac20), *(unsigned int *)($mcr06_scene_caller_this + 0x1ac24), *(unsigned int *)($mcr06_scene_caller_this + 0x1ac28), *(unsigned int *)($mcr06_scene_caller_this + 0x1ac2c), *(unsigned int *)($mcr06_scene_caller_this + 0x1ac90), *(unsigned int *)($mcr06_scene_caller_this + 0x1ac94), *(unsigned int *)($mcr06_scene_caller_this + 0x3808), *(unsigned int *)($mcr06_scene_caller_this + 0x380c)',
        "set $mcr08_type0_count = *(int *)($mcr06_scene_caller_this + 0xdedc)",
        "if $mcr08_type0_count > 0 && $mcr08_type0_count <= 256",
        "set $mcr08_type0_record = $mcr06_scene_caller_this + 0xa54",
        "set $mcr08_vehicle_source = *(unsigned int *)$mcr08_type0_record",
        "set $mcr08_vehicle_renderer = *(unsigned int *)($mcr08_type0_record + 0x14)",
        "if $mcr08_vehicle_source >= 0x10000 && $mcr08_vehicle_source + 0xc <= 0x4000000 && $mcr08_vehicle_renderer >= 0x10000 && $mcr08_vehicle_renderer + 0x284 <= 0x4000000",
        'printf "MCR08_VEHICLE_PROJECTED record=%#x source=%#x renderer=%#x source_xyz=%g,%g,%g source_bits=%#x,%#x,%#x angles_u16=%u,%u,%u extra_u32=%#x projected_xy_i16=%d,%d depth_i32=%d group=%u flags=%u\\n", $mcr08_type0_record, $mcr08_vehicle_source, $mcr08_vehicle_renderer, *(float *)$mcr08_vehicle_source, *(float *)($mcr08_vehicle_source + 4), *(float *)($mcr08_vehicle_source + 8), *(unsigned int *)$mcr08_vehicle_source, *(unsigned int *)($mcr08_vehicle_source + 4), *(unsigned int *)($mcr08_vehicle_source + 8), *(unsigned short *)($mcr08_type0_record + 0x18), *(unsigned short *)($mcr08_type0_record + 0x24), *(unsigned short *)($mcr08_type0_record + 0x26), *(unsigned int *)($mcr08_type0_record + 0x20), *(short *)($mcr08_type0_record + 4), *(short *)($mcr08_type0_record + 6), *(int *)($mcr08_type0_record + 8), *(unsigned char *)($mcr08_type0_record + 0xd), *(unsigned char *)($mcr08_type0_record + 0xe)',
        "else",
        'printf "MCR08_VEHICLE_PROJECTED=pointer_outside_bound record=%#x source=%#x renderer=%#x\\n", $mcr08_type0_record, $mcr08_vehicle_source, $mcr08_vehicle_renderer',
        "end",
        "else",
        'printf "MCR08_VEHICLE_PROJECTED=empty_type0 count=%d\\n", $mcr08_type0_count',
        "end",
    ]
    for category, base_offset, count_offset, stride in arrays:
        count = f"$mcr07_{category}_count"
        copied = f"$mcr07_{category}_copied"
        base = f"$mcr07_{category}_base"
        artifact = run_dir / f"mcr07-scene-array-{category}.bin"
        commands.extend(
            (
                f"set {count} = *(int *)($mcr06_scene_caller_this + 0x{count_offset:x})",
                f"set {copied} = 0",
                f"set {base} = $mcr06_scene_caller_this + 0x{base_offset:x}",
                f"if {count} >= 0 && {count} <= 4096",
                f"set {copied} = {count}",
                f"if {copied} > 256",
                f"set {copied} = 256",
                "end",
                f"if {base} >= 0x10000 && {base} + {copied} * 0x{stride:x} <= 0x4000000",
                f"if {copied} > 0",
                f"dump binary memory {artifact} {base} {base}+{copied}*0x{stride:x}",
                "end",
                f'printf "MCR07_SCENE_ARRAY_CAPTURE category={category} status=passed count=%d copied=%d stride={stride} truncated=%u\\n", {count}, {copied}, ({count} > {copied})',
                "else",
                f'printf "MCR07_SCENE_ARRAY_CAPTURE category={category} status=outside_bound count=%d copied=%d stride={stride}\\n", {count}, {copied}',
                "set $mcr07_scene_array_failures = $mcr07_scene_array_failures + 1",
                "end",
                "else",
                f'printf "MCR07_SCENE_ARRAY_CAPTURE category={category} status=invalid_count count=%d stride={stride}\\n", {count}',
                "set $mcr07_scene_array_failures = $mcr07_scene_array_failures + 1",
                "end",
            )
        )
    commands.extend(
        (
            "if $mcr07_scene_array_failures == 0",
            'printf "MCR07_SCENE_ARRAY_SNAPSHOT=passed scene=%#x\\n", $mcr06_scene_caller_this',
            "else",
            'printf "MCR07_SCENE_ARRAY_SNAPSHOT=partial scene=%#x failures=%u\\n", $mcr06_scene_caller_this, $mcr07_scene_array_failures',
            "end",
            "else",
            'printf "MCR07_SCENE_ARRAY_SNAPSHOT=outside_bound scene=%#x\\n", $mcr06_scene_caller_this',
            "end",
            "set $mcr08_scene_snapshot_done = 1",
            "disable 1",
            "continue",
            "end",
            "break *0x421913",
            "commands 2",
            "silent",
            "if $mcr08_scene_snapshot_done == 1",
            "if $mcr08_vehicle_renderer >= 0x10000 && $mcr08_vehicle_renderer + 0x284 <= 0x4000000",
        )
    )
    for offset, artifact in object_matrix_paths.items():
        commands.extend(
            (
                f"if $mcr08_vehicle_renderer >= 0x10000 && $mcr08_vehicle_renderer + 0x{offset + 0x40:x} <= 0x4000000",
                f"dump binary memory {artifact} $mcr08_vehicle_renderer+0x{offset:x} $mcr08_vehicle_renderer+0x{offset + 0x40:x}",
                "set $mcr08_vehicle_transform_done = 1",
                "end",
            )
        )
    commands.extend(
        (
            'printf "MCR08_VEHICLE_AFTER_RENDER renderer=%#x angles_u16=%u,%u,%u extra_u32=%#x renderer_11c=%#x matrix_184=%#x matrix_1c4=%#x matrix_204=%#x matrix_244=%#x\\n", $mcr08_vehicle_renderer, *(unsigned short *)($mcr08_type0_record + 0x18), *(unsigned short *)($mcr08_type0_record + 0x24), *(unsigned short *)($mcr08_type0_record + 0x26), *(unsigned int *)($mcr08_type0_record + 0x20), *(unsigned int *)($mcr08_vehicle_renderer + 0x11c), *(unsigned int *)($mcr08_vehicle_renderer + 0x184), *(unsigned int *)($mcr08_vehicle_renderer + 0x1c4), *(unsigned int *)($mcr08_vehicle_renderer + 0x204), *(unsigned int *)($mcr08_vehicle_renderer + 0x244)',
            "else",
            'printf "MCR08_VEHICLE_AFTER_RENDER=unavailable renderer=%#x\\n", $mcr08_vehicle_renderer',
            "end",
            f'shell timeout --signal=TERM --kill-after=1s 5s import -window root -depth 8 "ppm:{composed_frame_path}"',
            f'printf "MCR08_COMPOSED_FRAME_CAPTURE=attempted path={composed_frame_path}\\n"',
            'printf "MCR08_FRAME_STATE vehicle_transform_done=%u\\n", $mcr08_vehicle_transform_done',
            "disable 2",
            "detach",
            "quit",
            "else",
            "continue",
            "end",
            "end",
            "continue",
        )
    )
    return "\n".join(commands) + "\n"


def projected_body_snapshot_gdb_commands(port: int, run_dir: Path) -> str:
    """Capture the first projected body mesh and its face-call placement."""
    vertices_path = run_dir / "mcr08-projected-body-vertices.bin"
    face_vertices_path = run_dir / "mcr08-projected-body-vertices-before-faces.bin"
    wheel_renderer_state_path = run_dir / "mcr08-body-wheel-renderer-state.bin"
    matrices = {
        offset: run_dir / f"mcr08-body-matrix-{offset:x}.bin"
        for offset in (0x184, 0x1C4, 0x204, 0x244)
    }
    target_paths = {
        "RETURN": run_dir / "mcr08-body-directdraw-rows190-249-at-13700-return.rgb565",
        "PRE": run_dir / "mcr08-body-directdraw-rows190-249-before-faces.rgb565",
        "POST": run_dir / "mcr08-body-directdraw-rows190-249-after-faces.rgb565",
    }
    intermediate_paths = {
        "RETURN": run_dir / "mcr08-body-intermediate-at-13700-return.rgb565",
        "PRE": run_dir / "mcr08-body-intermediate-before-faces.rgb565",
        "POST": run_dir / "mcr08-body-intermediate-after-faces.rgb565",
    }

    def buffer_capture(stage: str) -> list[str]:
        key = stage.lower()
        return [
            f"set $mcr08_{key}_dd_target = *(unsigned int *)($mcr08_body_renderer + 0x0)",
            f"set $mcr08_{key}_dd_pitch = *(unsigned int *)($mcr08_body_renderer + 0x14)",
            f'printf "MCR08_BODY_DIRECTDRAW stage={stage.lower()} pointer=%#x pitch_words=%u\\n", $mcr08_{key}_dd_target, $mcr08_{key}_dd_pitch',
            f"if $mcr08_{key}_dd_target >= 0x10000 && $mcr08_{key}_dd_pitch > 0 && $mcr08_{key}_dd_pitch <= 640 && $mcr08_{key}_dd_target + $mcr08_{key}_dd_pitch * 480 * 2 <= 0x4000000",
            f"dump binary memory {target_paths[stage]} $mcr08_{key}_dd_target+$mcr08_{key}_dd_pitch*190*2 $mcr08_{key}_dd_target+$mcr08_{key}_dd_pitch*250*2",
            f'printf "MCR08_BODY_DIRECTDRAW_CAPTURE stage={stage.lower()} status=passed first_row=190 rows=60 bytes=%u\\n", $mcr08_{key}_dd_pitch * 60 * 2',
            "else",
            f'printf "MCR08_BODY_DIRECTDRAW_CAPTURE stage={stage.lower()} status=outside_bound\\n"',
            "end",
            f"set $mcr08_{key}_intermediate = *(unsigned int *)($mcr08_body_renderer + 0x14c)",
            f"set $mcr08_{key}_intermediate_width_words = *(int *)($mcr08_body_renderer + 0x158) / 2",
            f"set $mcr08_{key}_intermediate_height = *(int *)($mcr08_body_renderer + 0x154)",
            f'printf "MCR08_BODY_INTERMEDIATE stage={stage.lower()} pointer=%#x width=%d height=%d\\n", $mcr08_{key}_intermediate, $mcr08_{key}_intermediate_width_words, $mcr08_{key}_intermediate_height',
            f"if $mcr08_{key}_intermediate >= 0x10000 && $mcr08_{key}_intermediate_width_words > 0 && $mcr08_{key}_intermediate_width_words <= 2048 && $mcr08_{key}_intermediate_height > 0 && $mcr08_{key}_intermediate_height <= 2048",
            f"set $mcr08_{key}_intermediate_bytes = $mcr08_{key}_intermediate_width_words * $mcr08_{key}_intermediate_height * 2",
            f"if $mcr08_{key}_intermediate_bytes <= 4194304 && $mcr08_{key}_intermediate + $mcr08_{key}_intermediate_bytes <= 0x4000000",
            f"dump binary memory {intermediate_paths[stage]} $mcr08_{key}_intermediate $mcr08_{key}_intermediate+$mcr08_{key}_intermediate_bytes",
            f'printf "MCR08_BODY_INTERMEDIATE_CAPTURE stage={stage.lower()} status=passed bytes=%u\\n", $mcr08_{key}_intermediate_bytes',
            "else",
            f'printf "MCR08_BODY_INTERMEDIATE_CAPTURE stage={stage.lower()} status=outside_bound\\n"',
            "end",
            "else",
            f'printf "MCR08_BODY_INTERMEDIATE_CAPTURE stage={stage.lower()} status=layout_outside_bound\\n"',
            "end",
        ]
    commands = [
        "set pagination off",
        "set confirm off",
        f"target remote localhost:{port}",
        "handle SIGSEGV nostop noprint nopass",
        "set $mcr08_body_face_pending = 0",
        "set $mcr08_body_renderer = 0",
        "set $mcr08_body_node = 0",
        f"break *0x{PROJECTED_BODY_RETURN_SITE:08x}",
        "commands 1",
        "silent",
        "set $mcr08_body_node = $edi",
        "set $mcr08_body_scene = $esi",
        "set $mcr08_body_visible = $al",
        "if $mcr08_body_node >= 0x10000 && $mcr08_body_node + 0x2c <= 0x4000000",
        "set $mcr08_body_renderer = *(unsigned int *)($mcr08_body_node + 0x14)",
        'printf "MCR08_PROJECTED_BODY_RETURN pc=%#x visible=%u node=%#x scene=%#x renderer=%#x node_group=%u node_flags=%u projected_xy=%d,%d caller_offsets=%d,%d\\n", $pc, $mcr08_body_visible, $mcr08_body_node, $mcr08_body_scene, $mcr08_body_renderer, *(unsigned char *)($mcr08_body_node + 0x0c), *(unsigned char *)($mcr08_body_node + 0x0e), *(short *)($mcr08_body_node + 4), *(short *)($mcr08_body_node + 6), $ebx, $ebp',
        "if $mcr08_body_renderer >= 0x10000 && $mcr08_body_renderer + 0x2cc <= 0x4000000",
        'printf "MCR08_BODY_LIGHT_FIELDS x=%d y=%d z=%d\\n", *(int *)($mcr08_body_renderer + 0x128), *(int *)($mcr08_body_renderer + 0x12c), *(int *)($mcr08_body_renderer + 0x130)',
        f"dump binary memory {wheel_renderer_state_path} $mcr08_body_renderer+0x280 $mcr08_body_renderer+0x2cc",
        'printf "MCR08_BODY_WHEEL_RENDERER_STATE_CAPTURE=passed offset=0x280 bytes=76\\n"',
        "set $mcr08_body_vertex_pointer = *(unsigned int *)($mcr08_body_renderer + 0x40)",
        "set $mcr08_body_vertex_count = *(int *)($mcr08_body_renderer + 0x48)",
        "set $mcr08_body_vertex_bytes = $mcr08_body_vertex_count * 0x1c",
        'printf "MCR08_PROJECTED_BODY_VERTICES pointer=%#x count=%d stride=28 bytes=%d renderer_mode=%u bounds=%d,%d,%d,%d clip_extra=%d screen_fields=%d,%d matrix_angle_11c=%#x render_dims_284_288=%#x,%#x\\n", $mcr08_body_vertex_pointer, $mcr08_body_vertex_count, $mcr08_body_vertex_bytes, *(unsigned int *)($mcr08_body_renderer + 0x174), *(int *)($mcr08_body_renderer + 0x144), *(int *)($mcr08_body_renderer + 0x148), *(int *)($mcr08_body_renderer + 0x150), *(int *)($mcr08_body_renderer + 0x154), *(int *)($mcr08_body_renderer + 0x158), *(int *)($mcr08_body_renderer + 0x0c), *(int *)($mcr08_body_renderer + 0x10), *(unsigned int *)($mcr08_body_renderer + 0x11c), *(unsigned int *)($mcr08_body_renderer + 0x284), *(unsigned int *)($mcr08_body_renderer + 0x288)',
        "if $mcr08_body_vertex_pointer >= 0x10000 && $mcr08_body_vertex_count > 0 && $mcr08_body_vertex_count <= 512 && $mcr08_body_vertex_bytes <= 65536 && $mcr08_body_vertex_pointer + $mcr08_body_vertex_bytes <= 0x4000000",
        f"dump binary memory {vertices_path} $mcr08_body_vertex_pointer $mcr08_body_vertex_pointer+$mcr08_body_vertex_bytes",
        'printf "MCR08_PROJECTED_BODY_VERTICES_DUMP=passed bytes=%d\\n", $mcr08_body_vertex_bytes',
        "else",
        'printf "MCR08_PROJECTED_BODY_VERTICES_DUMP=outside_bound pointer=%#x count=%d bytes=%d\\n", $mcr08_body_vertex_pointer, $mcr08_body_vertex_count, $mcr08_body_vertex_bytes',
        "end",
    ]
    for offset, artifact in matrices.items():
        commands.extend(
            (
                f"dump binary memory {artifact} $mcr08_body_renderer+0x{offset:x} $mcr08_body_renderer+0x{offset + 0x40:x}",
                f'printf "MCR08_BODY_MATRIX_CAPTURE offset=0x{offset:x} bytes=64\\n"',
            )
        )
    commands.extend(
        (
            'printf "MCR08_PROJECTED_BODY_RECT_VALUES x0=%d y0=%d x1=%d y1=%d\\n", *(int *)($esp + 0x10), *(int *)($esp + 0x14), *(int *)($esp + 0x18), *(int *)($esp + 0x1c)',
            *buffer_capture("RETURN"),
            "if $mcr08_body_visible != 0",
            "set $mcr08_body_face_pending = 1",
            "disable 1",
            "continue",
            "else",
            'printf "MCR08_FACE_CALL_PRE=not_reached reason=FUN_00413700_returned_invisible\\n"',
            "disable 1",
            "disable 2",
            "detach",
            "quit",
            "end",
            "end",
            "else",
            'printf "MCR08_PROJECTED_BODY_RETURN=renderer_outside_bound node=%#x renderer=%#x\\n", $mcr08_body_node, $mcr08_body_renderer',
            "disable 1",
            "disable 2",
            "detach",
            "quit",
            "end",
            "end",
            f"break *0x{PROJECTED_FACE_CALL_SITE:08x} if $mcr08_body_face_pending == 1",
            "commands 2",
            "silent",
            'printf "MCR08_FACE_CALL_PRE pc=%#x ecx=%#x renderer=%#x node=%#x scene=%#x args_at_callsite_esp=%#x,%#x,%#x,%#x node_group=%u node_face_group=%u renderer_bounds=%d,%d,%d,%d matrix_angle_11c=%#x\\n", $pc, $ecx, $mcr08_body_renderer, $mcr08_body_node, $mcr08_body_scene, *(unsigned int *)$esp, *(unsigned int *)($esp + 4), *(unsigned int *)($esp + 8), *(unsigned int *)($esp + 12), *(unsigned char *)($mcr08_body_node + 0x0c), *(unsigned char *)($mcr08_body_node + 0x2a), *(int *)($mcr08_body_renderer + 0x144), *(int *)($mcr08_body_renderer + 0x148), *(int *)($mcr08_body_renderer + 0x150), *(int *)($mcr08_body_renderer + 0x154), *(unsigned int *)($mcr08_body_renderer + 0x11c)',
            "set $mcr08_face_vertex_pointer = *(unsigned int *)($mcr08_body_renderer + 0x40)",
            "set $mcr08_face_vertex_count = *(int *)($mcr08_body_renderer + 0x48)",
            "set $mcr08_face_vertex_bytes = $mcr08_face_vertex_count * 0x1c",
            "if $mcr08_face_vertex_pointer >= 0x10000 && $mcr08_face_vertex_count > 0 && $mcr08_face_vertex_count <= 512 && $mcr08_face_vertex_bytes <= 65536 && $mcr08_face_vertex_pointer + $mcr08_face_vertex_bytes <= 0x4000000",
            f"dump binary memory {face_vertices_path} $mcr08_face_vertex_pointer $mcr08_face_vertex_pointer+$mcr08_face_vertex_bytes",
            'printf "MCR08_FACE_VERTICES_DUMP=passed pointer=%#x count=%d bytes=%d\\n", $mcr08_face_vertex_pointer, $mcr08_face_vertex_count, $mcr08_face_vertex_bytes',
            "else",
            'printf "MCR08_FACE_VERTICES_DUMP=outside_bound pointer=%#x count=%d bytes=%d\\n", $mcr08_face_vertex_pointer, $mcr08_face_vertex_count, $mcr08_face_vertex_bytes',
            "end",
            'printf "MCR08_BODY_FACE_BUFFER_METADATA pointer=%#x pitch_words=%u intermediate=%#x width=%d height=%d\\n", *(unsigned int *)($mcr08_body_renderer + 0x0), *(unsigned int *)($mcr08_body_renderer + 0x14), *(unsigned int *)($mcr08_body_renderer + 0x14c), *(int *)($mcr08_body_renderer + 0x158) / 2, *(int *)($mcr08_body_renderer + 0x154)',
            "set $mcr08_rows = *(unsigned int *)$esp",
            "set $mcr08_counts = *(unsigned int *)($esp + 4)",
            "set $mcr08_row = 0",
            "while $mcr08_row < 36",
            "set $mcr08_rowptr = *(unsigned int *)($mcr08_rows + 4 * $mcr08_row)",
            "set $mcr08_words = *(int *)($mcr08_counts + 4 * $mcr08_row)",
            'printf "MCR08_ROW index=%d ptr=%#x words=%d\\n", $mcr08_row, $mcr08_rowptr, $mcr08_words',
            "if $mcr08_rowptr >= 0x10000 && $mcr08_rowptr < 0x4000000 && $mcr08_words > 0 && $mcr08_words <= 384",
            "set $mcr08_i = 0",
            "while $mcr08_i + 2 < $mcr08_words",
            'printf "MCR08_RUN row=%d left=%d right=%d flags=%u\\n", $mcr08_row, *(short *)($mcr08_rowptr + $mcr08_i*2), *(short *)($mcr08_rowptr + $mcr08_i*2 + 2), *(unsigned short *)($mcr08_rowptr + $mcr08_i*2 + 4)',
            "set $mcr08_i = $mcr08_i + 3",
            "end",
            "end",
            "set $mcr08_row = $mcr08_row + 1",
            "end",
            *buffer_capture("PRE"),
            'printf "MCR08_BODY_FACE_CALL_CAPTURE=passed\\n"',
            "disable 2",
            "set $mcr08_body_face_pending = 2",
            "continue",
            "end",
            "break *0x4242cd if $mcr08_body_face_pending == 2",
            "commands 3",
            "silent",
            *buffer_capture("POST"),
            "set $mcr08_faces = *(unsigned int *)($mcr08_body_renderer + 0x3c)",
            "set $mcr08_face_count = *(int *)($mcr08_body_renderer + 0x44)",
            'printf "MCR08_PREPARED_FACES pointer=%#x count=%d\\n", $mcr08_faces, $mcr08_face_count',
            "if $mcr08_faces >= 0x10000 && $mcr08_face_count > 0 && $mcr08_face_count <= 512 && $mcr08_faces + $mcr08_face_count * 0x34 <= 0x4000000",
            f"dump binary memory {run_dir / 'mcr08-prepared-faces.bin'} $mcr08_faces $mcr08_faces+$mcr08_face_count*0x34",
            "end",
            'printf "MCR08_BODY_FACE_POST_CAPTURE=passed\\n"',
            "disable 3",
            "detach",
            "quit",
            "end",
            "break *0x423eb5 if *(int *)($ecx + 0x48) == 198",
            "commands 4",
            "silent",
            "set $mcr08_shadow_renderer = $ecx",
            "set $mcr08_shadow_target = *(unsigned int *)($ecx)",
            "set $mcr08_shadow_pitch = *(unsigned int *)($ecx + 0x14)",
            'printf "MCR08_QUAD_PRE renderer=%#x target=%#x pitch=%u\\n", $ecx, $mcr08_shadow_target, $mcr08_shadow_pitch',
            "if $mcr08_shadow_target >= 0x10000 && $mcr08_shadow_pitch == 640 && $mcr08_shadow_target + 640*250*2 <= 0x4000000",
            f"dump binary memory {run_dir / 'mcr08-quad-before.rgb565'} $mcr08_shadow_target+$mcr08_shadow_pitch*190*2 $mcr08_shadow_target+$mcr08_shadow_pitch*250*2",
            f"dump binary memory {run_dir / 'mcr08-quad-vertices.bin'} $mcr08_shadow_renderer+0x5c $mcr08_shadow_renderer+0xcc",
            "set $mcr08_quad_pending = 1",
            "end",
            "disable 4",
            "continue",
            "end",
            "break *0x423eba if $mcr08_quad_pending == 1",
            "commands 5",
            "silent",
            f"dump binary memory {run_dir / 'mcr08-quad-after.rgb565'} $mcr08_shadow_target+$mcr08_shadow_pitch*190*2 $mcr08_shadow_target+$mcr08_shadow_pitch*250*2",
            'printf "MCR08_QUAD_POST=passed\\n"',
            "disable 5",
            "continue",
            "end",
            "set $mcr08_quad_pending = 0",
            "continue",
        )
    )
    return "\n".join(commands) + "\n"


def projected_polygon_entry_gdb_commands(port: int, run_dir: Path) -> str:
    """Capture one type-2 dispatch and its first target-changing polygon."""
    descriptor_sets_path = run_dir / "mcr07-scene-object-descriptor-sets.bin"
    primitive_path = run_dir / "mcr07-projected-polygon-current.bin"
    changed_polygon_path = run_dir / "mcr07-first-changed-polygon.bin"
    selected_descriptors_path = run_dir / "mcr07-selected-projected-descriptors.bin"
    store_before_path = run_dir / "mcr07-first-pixel-store-before.rgb565"
    store_after_path = run_dir / "mcr07-first-pixel-store-after.rgb565"
    return f'''set pagination off
set confirm off
target remote localhost:{port}
handle SIGSEGV nostop noprint nopass
set $mcr06_scene_caller_this = 0
set $mcr06_scene_target_pointer = 0
set $mcr06_scene_target_pitch_words = 0
set $mcr07_type2_node = 0
set $mcr07_polygon_entry_index = 0
set $mcr07_store_seen = 0
set $mcr07_current_polygon = 0
set $mcr07_polygon_loop_index = 0
set $mcr07_raster_output = 0
set $mcr07_raster_buffer_bytes = 0
set $mcr07_raster_pitch_words = 0
set $mcr07_raster_height = 0
break *0x421880
commands 1
silent
set $mcr06_scene_caller_this = $ecx
set $mcr06_scene_target_pointer = *(unsigned int *)$esp
set $mcr06_scene_target_pitch_words = *(unsigned int *)($esp + 4)
set $mcr07_owner_candidate = $mcr06_scene_caller_this - 0x843c
if $mcr07_owner_candidate >= 0x10000 && $mcr07_owner_candidate + 0x414b4 <= 0x4000000
printf "MCR07_SCENE_RENDER_CALLSITE scene=%#x owner_candidate=%#x selected_course_resource_raw=%#x target=%#x pitch_words=%u\\n", $mcr06_scene_caller_this, $mcr07_owner_candidate, *(unsigned int *)($mcr07_owner_candidate + 0x414b0), $mcr06_scene_target_pointer, $mcr06_scene_target_pitch_words
printf "MCR07_SCENE_RENDER_CALLSITE_CAPTURE=passed\\n"
else
printf "MCR07_SCENE_RENDER_CALLSITE=owner_outside_bound scene=%#x target=%#x pitch_words=%u\\n", $mcr06_scene_caller_this, $mcr06_scene_target_pointer, $mcr06_scene_target_pitch_words
end
set $mcr07_queue_head = *(unsigned int *)($mcr06_scene_caller_this + 0x1ac08)
set $mcr07_queue_count = 0
printf "MCR07_SCENE_QUEUE_BEGIN queue=list_1ac08 head=%#x\\n", $mcr07_queue_head
while $mcr07_queue_head != 0 && $mcr07_queue_count < 8
if $mcr07_queue_head >= 0x10000 && $mcr07_queue_head + 0x20 <= 0x4000000
set $mcr07_node = $mcr07_queue_head
set $mcr07_queue_next = *(unsigned int *)($mcr07_node + 0x10)
printf "MCR07_SCENE_QUEUE_ITEM queue=list_1ac08 index=%u node=%#x field_0=%#x next=%#x type=%u group=%u x=%d y=%d z=%d renderer_field=%u\\n", $mcr07_queue_count, $mcr07_node, *(unsigned int *)$mcr07_node, $mcr07_queue_next, *(unsigned char *)($mcr07_node + 0x0d), *(unsigned char *)($mcr07_node + 0x0c), *(short *)($mcr07_node + 4), *(short *)($mcr07_node + 6), *(short *)($mcr07_node + 8), *(unsigned int *)($mcr07_node + 0x14)
set $mcr07_queue_head = $mcr07_queue_next
set $mcr07_queue_count = $mcr07_queue_count + 1
else
printf "MCR07_SCENE_QUEUE_ITEM=outside_bound pointer=%#x\\n", $mcr07_queue_head
set $mcr07_queue_head = 0
end
end
printf "MCR07_SCENE_QUEUE_END queue=list_1ac08 count=%u\\n", $mcr07_queue_count
disable 1
continue
end
break *0x4240f6
commands 2
silent
set $mcr07_type2_node = *(unsigned int *)($esp + 0x38)
set $mcr07_owner_candidate = $esi - 0x843c
if $mcr07_owner_candidate >= 0x10000 && $mcr07_owner_candidate + 0x414b4 <= 0x4000000 && $mcr07_owner_candidate + 0xdee8 <= 0x4000000 && $mcr07_type2_node >= 0x10000 && $mcr07_type2_node + 0x18 <= 0x4000000
printf "MCR07_SCENE_TYPE2_LIST_RENDER callsite=%#x scene=%#x owner_candidate=%#x selected_course_resource_raw=%#x list_head=%#x node=%#x node_field_0=%#x node_is_head=%u next=%#x group=%u type=%u x=%d y=%d z=%d renderer_field=%u category2_array=%#x category2_count=%u\\n", $pc, $esi, $mcr07_owner_candidate, *(unsigned int *)($mcr07_owner_candidate + 0x414b0), *(unsigned int *)($esi + 0x1ac08), $mcr07_type2_node, *(unsigned int *)$mcr07_type2_node, $mcr07_type2_node == *(unsigned int *)($esi + 0x1ac08), *(unsigned int *)($mcr07_type2_node + 0x10), *(unsigned char *)($mcr07_type2_node + 0x0c), *(unsigned char *)($mcr07_type2_node + 0x0d), *(short *)($mcr07_type2_node + 4), *(short *)($mcr07_type2_node + 6), *(short *)($mcr07_type2_node + 8), *(unsigned int *)($mcr07_type2_node + 0x14), $esi + 0x88e4, *(unsigned int *)($esi + 0xdee4)
else
printf "MCR07_SCENE_TYPE2_LIST_RENDER=outside_bound node=%#x owner_candidate=%#x\\n", $mcr07_type2_node, $mcr07_owner_candidate
end
disable 2
disable 3
continue
end
break *0x4243c4
commands 3
silent
set $mcr07_type2_node = $edi
set $mcr07_owner_candidate = $esi - 0x843c
if $mcr07_owner_candidate >= 0x10000 && $mcr07_owner_candidate + 0x414b4 <= 0x4000000 && $mcr07_owner_candidate + 0xdee8 <= 0x4000000 && $mcr07_type2_node >= 0x10000 && $mcr07_type2_node + 0x18 <= 0x4000000
printf "MCR07_DEPTH_SORTED_TYPE2_RENDER callsite=%#x scene=%#x owner_candidate=%#x selected_course_resource_raw=%#x depth_sorted_head=%#x node=%#x node_is_head=%u next=%#x group=%u type=%u x=%d y=%d z=%d renderer_field=%u category2_array=%#x category2_count=%u\\n", $pc, $esi, $mcr07_owner_candidate, *(unsigned int *)($mcr07_owner_candidate + 0x414b0), *(unsigned int *)($esi + 0x1ac04), $mcr07_type2_node, $mcr07_type2_node == *(unsigned int *)($esi + 0x1ac04), *(unsigned int *)($mcr07_type2_node + 0x10), *(unsigned char *)($mcr07_type2_node + 0x0c), *(unsigned char *)($mcr07_type2_node + 0x0d), *(short *)($mcr07_type2_node + 4), *(short *)($mcr07_type2_node + 6), *(short *)($mcr07_type2_node + 8), *(unsigned int *)($mcr07_type2_node + 0x14), $esi + 0x88e4, *(unsigned int *)($esi + 0xdee4)
else
printf "MCR07_DEPTH_SORTED_TYPE2_RENDER=outside_bound node=%#x owner_candidate=%#x\\n", $mcr07_type2_node, $mcr07_owner_candidate
end
disable 3
continue
end
break *0x43a090 if $mcr07_type2_node != 0
commands 4
silent
set $mcr07_raster_context = $ecx
set $mcr07_polygon_entry_index = 1
set $mcr07_projected_scene_candidate = $mcr07_raster_context - 0xdef0
set $mcr07_object_base_candidate = $mcr07_projected_scene_candidate + 0x2bc20
set $mcr07_primitive = *(unsigned int *)($esp + 4)
set $mcr07_primitive_vertices = *(signed char *)($mcr07_primitive + 0x28)
set $mcr07_raster_return_address = *(unsigned int *)$esp
set $mcr07_raster_output = *(unsigned int *)($mcr07_raster_context + 0x2800)
set $mcr07_raster_pitch_words = *(int *)($mcr07_raster_context + 0x2890)
set $mcr07_raster_height = *(int *)($mcr07_raster_context + 0x2894)
set $mcr07_raster_clip_height = *(int *)($mcr07_raster_context + 0x2898)
set $mcr07_raster_row_table = *(unsigned int *)($mcr07_raster_context + 0x28a0)
set $mcr07_selected_descriptors = $mcr07_projected_scene_candidate + 0xe6ac
set $mcr07_selected_descriptor_count = *(int *)($mcr07_projected_scene_candidate + 0xe6dc)
set $mcr07_owner_candidate = $mcr06_scene_caller_this - 0x843c
set $mcr07_polygon_count = *(int *)($mcr07_raster_context + 0x7f0)
printf "MCR07_PROJECTED_POLYGON_RASTERIZER_ENTRY polygon_index=%u eip=%#x caller_return=%#x raster_context=%#x scene_candidate=%#x scene_context_matches=%u object_base_candidate=%#x polygon=%#x vertex_count=%d raster_target=%#x raster_pitch_words=%d raster_height=%d raster_clip_height=%d row_table=%#x scene_target=%#x scene_pitch_words=%u target_matches_scene=%u polygon_count=%d selected_descriptor_count=%d selected_course_resource_raw=%#x\\n", $mcr07_polygon_entry_index, $pc, $mcr07_raster_return_address, $mcr07_raster_context, $mcr07_projected_scene_candidate, $mcr07_projected_scene_candidate == $mcr06_scene_caller_this, $mcr07_object_base_candidate, $mcr07_primitive, $mcr07_primitive_vertices, $mcr07_raster_output, $mcr07_raster_pitch_words, $mcr07_raster_height, $mcr07_raster_clip_height, $mcr07_raster_row_table, $mcr06_scene_target_pointer, $mcr06_scene_target_pitch_words, $mcr07_raster_output == $mcr06_scene_target_pointer, $mcr07_polygon_count, $mcr07_selected_descriptor_count, *(unsigned int *)($mcr07_owner_candidate + 0x414b0)
if $mcr07_primitive_vertices >= 4 && $mcr07_primitive >= 0x10000 && $mcr07_primitive + 0x10 <= 0x4000000
set $mcr07_vertex0 = *(unsigned int *)$mcr07_primitive
set $mcr07_vertex1 = *(unsigned int *)($mcr07_primitive + 4)
set $mcr07_vertex2 = *(unsigned int *)($mcr07_primitive + 8)
set $mcr07_vertex3 = *(unsigned int *)($mcr07_primitive + 12)
if $mcr07_vertex0 >= 0x10000 && $mcr07_vertex0 + 0x26 <= 0x4000000 && $mcr07_vertex1 >= 0x10000 && $mcr07_vertex1 + 0x26 <= 0x4000000 && $mcr07_vertex2 >= 0x10000 && $mcr07_vertex2 + 0x26 <= 0x4000000 && $mcr07_vertex3 >= 0x10000 && $mcr07_vertex3 + 0x26 <= 0x4000000
printf "MCR07_PROJECTED_VERTEX index=0 pointer=%#x x_fixed_raw=%d y_fixed_raw=%d field_24=%d\\n", $mcr07_vertex0, *(int *)($mcr07_vertex0 + 0x18), *(int *)($mcr07_vertex0 + 0x1c), *(short *)($mcr07_vertex0 + 0x24)
printf "MCR07_PROJECTED_VERTEX index=1 pointer=%#x x_fixed_raw=%d y_fixed_raw=%d field_24=%d\\n", $mcr07_vertex1, *(int *)($mcr07_vertex1 + 0x18), *(int *)($mcr07_vertex1 + 0x1c), *(short *)($mcr07_vertex1 + 0x24)
printf "MCR07_PROJECTED_VERTEX index=2 pointer=%#x x_fixed_raw=%d y_fixed_raw=%d field_24=%d\\n", $mcr07_vertex2, *(int *)($mcr07_vertex2 + 0x18), *(int *)($mcr07_vertex2 + 0x1c), *(short *)($mcr07_vertex2 + 0x24)
printf "MCR07_PROJECTED_VERTEX index=3 pointer=%#x x_fixed_raw=%d y_fixed_raw=%d field_24=%d\\n", $mcr07_vertex3, *(int *)($mcr07_vertex3 + 0x18), *(int *)($mcr07_vertex3 + 0x1c), *(short *)($mcr07_vertex3 + 0x24)
else
printf "MCR07_PROJECTED_VERTEX_CAPTURE=outside_bound\\n"
end
else
printf "MCR07_PROJECTED_VERTEX_CAPTURE=unexpected_count\\n"
end
if $mcr07_primitive >= 0x10000 && $mcr07_primitive + 0x50 <= 0x4000000
dump binary memory {primitive_path} $mcr07_primitive ($mcr07_primitive + 0x50)
printf "MCR07_PROJECTED_POLYGON_DUMP=passed pointer=%#x bytes=80\\n", $mcr07_primitive
else
printf "MCR07_PROJECTED_POLYGON_DUMP=outside_bound polygon=%#x\\n", $mcr07_primitive
end
if $mcr07_selected_descriptor_count >= 0 && $mcr07_selected_descriptor_count <= 12 && $mcr07_selected_descriptors >= 0x10000 && $mcr07_selected_descriptors + $mcr07_selected_descriptor_count * 4 <= 0x4000000
if $mcr07_selected_descriptor_count > 0
dump binary memory {selected_descriptors_path} $mcr07_selected_descriptors ($mcr07_selected_descriptors + $mcr07_selected_descriptor_count * 4)
printf "MCR07_SELECTED_PROJECTED_DESCRIPTORS_DUMP=passed pointer=%#x count=%d\\n", $mcr07_selected_descriptors, $mcr07_selected_descriptor_count
end
else
printf "MCR07_SELECTED_PROJECTED_DESCRIPTORS_DUMP=outside_bound pointer=%#x count=%d\\n", $mcr07_selected_descriptors, $mcr07_selected_descriptor_count
end
if $mcr07_object_base_candidate >= 0x10000 && $mcr07_object_base_candidate + 0x4f0 <= 0x4000000
dump binary memory {descriptor_sets_path} $mcr07_object_base_candidate ($mcr07_object_base_candidate + 0x4f0)
printf "MCR07_SCENE_OBJECT_DESCRIPTOR_SETS_DUMP=passed pointer=%#x bytes=1264\\n", $mcr07_object_base_candidate
else
printf "MCR07_SCENE_OBJECT_DESCRIPTOR_SETS_DUMP=outside_bound pointer=%#x\\n", $mcr07_object_base_candidate
end
if $mcr07_raster_output >= 0x10000 && $mcr07_raster_pitch_words > 0 && $mcr07_raster_pitch_words <= 4096 && $mcr07_raster_height > 0 && $mcr07_raster_height <= 2048 && $mcr07_raster_pitch_words * $mcr07_raster_height * 2 <= 4194304 && $mcr07_raster_output + $mcr07_raster_pitch_words * $mcr07_raster_height * 2 <= 0x4000000
set $mcr07_raster_buffer_bytes = $mcr07_raster_pitch_words * $mcr07_raster_height * 2
printf "MCR07_RASTER_TARGET_IDENTITY=passed pointer=%#x pitch_words=%d height=%d bytes=%d\\n", $mcr07_raster_output, $mcr07_raster_pitch_words, $mcr07_raster_height, $mcr07_raster_buffer_bytes
else
printf "MCR07_RASTER_TARGET_IDENTITY=outside_bound pointer=%#x pitch_words=%d height=%d\\n", $mcr07_raster_output, $mcr07_raster_pitch_words, $mcr07_raster_height
end
printf "MCR07_PROJECTED_POLYGON_RASTERIZER_ENTRY_CAPTURE=passed\\n"
disable 4
continue
end
break *0x439f3b if $mcr07_type2_node != 0
commands 5
silent
set $mcr07_return_target = $mcr07_raster_output
set $mcr07_return_buffer_bytes = $mcr07_raster_buffer_bytes
printf "MCR07_TYPE2_OBJECT_RENDER_RETURN eip=%#x node=%#x polygon_count=%d changed_pixel_store=%u\\n", $pc, $mcr07_type2_node, $mcr07_polygon_count, $mcr07_store_seen
printf "MCR07_TYPE2_OBJECT_RENDER_RETURN_CAPTURE=passed pointer=%#x pitch_words=%d height=%d bytes=%d\\n", $mcr07_return_target, $mcr07_raster_pitch_words, $mcr07_raster_height, $mcr07_return_buffer_bytes
if $mcr07_store_seen == 0
printf "MCR07_TYPE2_OBJECT_NO_CHANGED_PIXEL_STORE=passed declared_polygon_count=%d\\n", $mcr07_polygon_count
end
printf "MCR07_PROJECTED_POLYGON_RASTERIZER_CAPTURE=passed\\n"
detach
quit
end
break *0x43a66c if $mcr07_type2_node != 0 && $mcr07_store_seen == 0 && $mcr07_raster_output >= 0x10000 && $mcr07_raster_buffer_bytes > 0 && $ecx >= $mcr07_raster_output && $ecx + 2 <= $mcr07_raster_output + $mcr07_raster_buffer_bytes && $esp >= 0x10000 && $esp + 0x108 <= 0x4000000 && *(unsigned short *)$ecx != ($ax & 0xffff)
commands 6
silent
set $mcr07_store_seen = 1
set $mcr07_store_address = $ecx
set $mcr07_store_old = *(unsigned short *)$ecx
set $mcr07_store_new = $ax & 0xffff
set $mcr07_store_word_offset = ($ecx - $mcr07_raster_output) / 2
set $mcr07_current_polygon = *(unsigned int *)($esp + 0x104)
set $mcr07_polygon_loop_index = *(unsigned int *)($esp + 0x0c)
printf "MCR07_RASTER_FIRST_CHANGED_PIXEL_STORE polygon_loop_index=%u polygon=%#x node=%#x target=%#x address=%#x word_offset=%u x=%u y=%u old=%#x new=%#x\\n", $mcr07_polygon_loop_index, $mcr07_current_polygon, $mcr07_type2_node, $mcr07_raster_output, $mcr07_store_address, $mcr07_store_word_offset, $mcr07_store_word_offset % $mcr07_raster_pitch_words, $mcr07_store_word_offset / $mcr07_raster_pitch_words, $mcr07_store_old, $mcr07_store_new
if $mcr07_current_polygon >= 0x10000 && $mcr07_current_polygon + 0x50 <= 0x4000000
printf "MCR07_RASTER_CHANGED_POLYGON vertex_count=%d\\n", *(signed char *)($mcr07_current_polygon + 0x28)
dump binary memory {changed_polygon_path} $mcr07_current_polygon ($mcr07_current_polygon + 0x50)
printf "MCR07_RASTER_CHANGED_POLYGON_DUMP=passed pointer=%#x bytes=80\\n", $mcr07_current_polygon
else
printf "MCR07_RASTER_CHANGED_POLYGON_DUMP=outside_bound pointer=%#x\\n", $mcr07_current_polygon
end
dump binary memory {store_before_path} $mcr07_store_address ($mcr07_store_address + 2)
printf "MCR07_RASTER_FIRST_PIXEL_STORE_BEFORE_DUMP=passed address=%#x bytes=2\\n", $mcr07_store_address
printf "MCR07_RASTER_FIRST_CHANGED_PIXEL_STORE_CAPTURE=passed\\n"
disable 6
continue
end
break *0x43a66f if $mcr07_store_seen == 1
commands 7
silent
set $mcr07_store_actual = *(unsigned short *)$mcr07_store_address
dump binary memory {store_after_path} $mcr07_store_address ($mcr07_store_address + 2)
printf "MCR07_RASTER_FIRST_CHANGED_PIXEL_STORE_AFTER address=%#x expected=%#x actual=%#x value_matches=%u\\n", $mcr07_store_address, $mcr07_store_new, $mcr07_store_actual, $mcr07_store_actual == $mcr07_store_new
printf "MCR07_RASTER_FIRST_PIXEL_STORE_AFTER_DUMP=passed address=%#x bytes=2\\n", $mcr07_store_address
disable 7
continue
end
continue
'''


def environment_only_gdb_commands(
    port: int, run_dir: Path, trace_point_query: bool = False
) -> str:
    """Trace the course tile blitter without the broader MCR-06 probes."""
    entry_capture_path = run_dir / "mcr07-environment-entry-frame.ppm"
    fallback_capture_path = run_dir / "mcr07-environment-no-map-entry-frame.ppm"
    pattern_path = run_dir / "mcr07-first-tile-pattern.bin"
    clipped_pattern_path = run_dir / "mcr07-first-clipped-tile-pattern.bin"
    decoded_tile_path = run_dir / "mcr07-first-tile-rgb565.bin"
    course_surface_path = run_dir / "mcr07-course-render-target.rgb565"
    decoded_samples_path = run_dir / "mcr07-first-tile-decoded-samples.bin"
    tile_working_colors_path = run_dir / "mcr07-first-tile-working-colors.bin"
    tile_lookup_path = run_dir / "mcr07-tile-render-lookup.bin"
    tile_pixel_lookup_path = run_dir / "mcr07-tile-pixel-format-lookup.bin"
    tile_palette_inputs_path = run_dir / "mcr07-tile-palette-inputs.bin"
    tile_format_fields_path = run_dir / "mcr07-tile-format-fields.bin"
    point_query_commands = ""
    if trace_point_query:
        point_query_commands = '''set $mcr07_point_query_seen = 0
break *0x421d70 if $mcr07_point_query_seen == 0
commands 13
silent
set $mcr07_point_query_seen = 1
set $mcr07_point_query_owner = $ecx
set $mcr07_point_query_samples = *(unsigned int *)($ecx + 0x83dc)
set $mcr07_point_query_count = *(int *)($ecx + 0x83e4)
printf "MCR07_POINT_FACE_QUERY_ENTRY owner=%#x course_object=%#x selected_course_resource_raw=%#x sample_array=%#x sample_count=%d vertex_table=%#x face_table=%#x return=%#x\\n", $ecx, $ecx + 0x44c0, *(unsigned int *)($ecx + 0x414b0), $mcr07_point_query_samples, $mcr07_point_query_count, *(unsigned int *)($ecx + 0x7d10), *(unsigned int *)($ecx + 0x44c0 + 0x3854), *(unsigned int *)$esp
if $mcr07_point_query_count == 0
printf "MCR07_POINT_FACE_SAMPLES=empty\\n"
else
if $mcr07_point_query_count > 0 && $mcr07_point_query_count <= 4096 && $mcr07_point_query_samples >= 0x10000 && $mcr07_point_query_samples + 16 * 0x1c <= 0x4000000
set $mcr07_point_query_index = 0
while $mcr07_point_query_index < $mcr07_point_query_count && $mcr07_point_query_index < 16
set $mcr07_point_query_record = $mcr07_point_query_samples + $mcr07_point_query_index * 0x1c
printf "MCR07_POINT_FACE_SAMPLE phase=entry index=%u address=%#x x_bits=%#x y_bits=%#x z_bits=%#x selected_face_before=%d\\n", $mcr07_point_query_index, $mcr07_point_query_record, *(unsigned int *)$mcr07_point_query_record, *(unsigned int *)($mcr07_point_query_record + 4), *(unsigned int *)($mcr07_point_query_record + 8), *(short *)($mcr07_point_query_record + 0x1a)
set $mcr07_point_query_index = $mcr07_point_query_index + 1
end
else
printf "MCR07_POINT_FACE_SAMPLES=outside_bound\\n"
end
end
printf "MCR07_POINT_FACE_QUERY_CAPTURE=entry_only; detaching before target resumes\\n"
detach
quit
end
'''
    return f'''set pagination off
set confirm off
target remote localhost:{port}
set scheduler-locking step
handle SIGSEGV nostop noprint nopass
set $mcr07_map_object = 0
set $mcr07_frame_flips_without_map = 0
set $mcr07_tile_workspace_dumped = 0
set $mcr07_render_tables_dumped = 0
break *0x4215ef
commands 1
silent
printf "MCR07_FRAME_BODY_ENTER owner=%#x selected_course_resource_raw=%#x scene_item_count=%d\\n", $esi, *(unsigned int *)($esi + 0x414b0), *(int *)($esi + 0x41000)
disable 1
continue
end
break *0x421712
commands 2
silent
printf "MCR07_MAP_CALL_SITE site=0x421712 owner=%#x course_object=%#x selected_course_resource_raw=%#x scene_item_count=%d stack_args=%#x,%#x,%#x,%#x,%#x,%#x,%#x,%#x\\n", $esi, $esi + 0x44c0, *(unsigned int *)($esi + 0x414b0), *(int *)($esi + 0x41000), *(unsigned int *)($esp + 4), *(unsigned int *)($esp + 8), *(unsigned int *)($esp + 12), *(unsigned int *)($esp + 16), *(unsigned int *)($esp + 20), *(unsigned int *)($esp + 24), *(unsigned int *)($esp + 28), *(unsigned int *)($esp + 32)
disable 2
continue
end
break *0x421768
commands 3
silent
printf "MCR07_MAP_CALL_SITE site=0x421768 owner=%#x course_object=%#x selected_course_resource_raw=%#x scene_item_count=%d stack_args=%#x,%#x,%#x,%#x,%#x,%#x,%#x,%#x\\n", $esi, $esi + 0x44c0, *(unsigned int *)($esi + 0x414b0), *(int *)($esi + 0x41000), *(unsigned int *)($esp + 4), *(unsigned int *)($esp + 8), *(unsigned int *)($esp + 12), *(unsigned int *)($esp + 16), *(unsigned int *)($esp + 20), *(unsigned int *)($esp + 24), *(unsigned int *)($esp + 28), *(unsigned int *)($esp + 32)
disable 3
continue
end
break *0x421880
commands 4
silent
printf "MCR07_GENERIC_SCENE_CALL owner=%#x scene_context=%#x selected_course_resource_raw=%#x scene_item_count=%d\\n", $esi, $esi + 0x843c, *(unsigned int *)($esi + 0x414b0), *(int *)($esi + 0x41000)
disable 4
continue
end
break *0x44bd80
commands 5
silent
if $mcr07_map_object == 0 && $ecx >= 0x10000 && $ecx + 0x3f84 <= 0x4000000
set $mcr07_map_object = $ecx
set $mcr07_vertices = *(unsigned int *)($ecx + 0x3850)
set $mcr07_faces = *(unsigned int *)($ecx + 0x3854)
set $mcr07_vertex_count = *(unsigned int *)($ecx + 0x3f2c)
set $mcr07_face_count = *(unsigned int *)($ecx + 0x3f30)
set $mcr07_aux_face_list = *(unsigned int *)($ecx + 0x3f20)
set $mcr07_aux_face_count = *(unsigned int *)($ecx + 0x3f28)
set $mcr07_cell_records = *(unsigned int *)($ecx + 0x3e98)
set $mcr07_cell_record_count = *(unsigned int *)($ecx + 0x3f50)
set $mcr07_row_pointer = *(unsigned int *)($ecx + 0x10)
set $mcr07_row_min = *(int *)($ecx + 0x810)
set $mcr07_row_max = *(int *)($ecx + 0x1010)
set $mcr07_render_target = *(unsigned int *)($esp + 4)
set $mcr07_render_pitch = *(int *)($esp + 24)
set $mcr07_render_height = *(int *)($esp + 20) + 1
printf "MCR07_ENVIRONMENT_RENDER_ENTRY function=0x44bd80 course_object=%#x selected_course_resource_raw=%#x target=%#x x0=%d y0=%d x1=%d y1=%d pitch=%d camera_x=%d camera_y=%d row0_pointer=%#x row0_min=%d row0_max=%d vertex_table=%#x vertex_count=%u face_table=%#x face_count=%u auxiliary_face_list=%#x auxiliary_face_count=%u cell_records=%#x cell_record_count=%u\\n", $ecx, *(unsigned int *)(($ecx - 0x44c0) + 0x414b0), *(unsigned int *)($esp + 4), *(int *)($esp + 8), *(int *)($esp + 12), *(int *)($esp + 16), *(int *)($esp + 20), *(int *)($esp + 24), *(int *)($esp + 28), *(int *)($esp + 32), $mcr07_row_pointer, $mcr07_row_min, $mcr07_row_max, $mcr07_vertices, $mcr07_vertex_count, $mcr07_faces, $mcr07_face_count, $mcr07_aux_face_list, $mcr07_aux_face_count, $mcr07_cell_records, $mcr07_cell_record_count
disable 5
end
continue
end
break *0x406f10
commands 6
silent
if $mcr07_map_object != 0 && $ecx == $mcr07_map_object + 0x27dc
set $mcr07_pattern = *(unsigned int *)($esp + 4)
set $mcr07_tile_target = *(unsigned int *)($esp + 8)
printf "MCR07_TILE_PATTERN_ENTRY function=0x406f10 helper=%#x pattern=%#x pattern_header=%u target=%#x pitch=%d belongs_to_course_map=1\\n", $ecx, $mcr07_pattern, *(unsigned char *)$mcr07_pattern, $mcr07_tile_target, *(int *)($esp + 12)
if $mcr07_pattern >= 0x10000 && $mcr07_pattern + 0x400 <= 0x4000000
dump binary memory {pattern_path} $mcr07_pattern ($mcr07_pattern + 0x400)
printf "MCR07_TILE_PATTERN_DUMP=passed bytes=1024 path={pattern_path}\\n"
end
if $mcr07_render_tables_dumped == 0
set $mcr07_pattern_lookup = *(unsigned int *)($ecx + 0x394)
set $mcr07_pixel_lookup = *(unsigned int *)($ecx + 0x6f8)
printf "MCR07_RENDER_TABLES helper=%#x course_palette_parameter=%d pattern_lookup=%#x pixel_format_lookup=%#x\\n", $ecx, *(short *)($mcr07_map_object + 0x37f8), $mcr07_pattern_lookup, $mcr07_pixel_lookup
if $mcr07_pattern_lookup >= 0x10000 && $mcr07_pattern_lookup + 0x20000 <= 0x4000000
dump binary memory {tile_lookup_path} $mcr07_pattern_lookup ($mcr07_pattern_lookup + 0x20000)
printf "MCR07_PATTERN_LOOKUP_DUMP=passed bytes=131072 path={tile_lookup_path}\\n"
end
if $mcr07_pixel_lookup >= 0x10000 && $mcr07_pixel_lookup + 0x100000 <= 0x4000000
dump binary memory {tile_pixel_lookup_path} $mcr07_pixel_lookup ($mcr07_pixel_lookup + 0x100000)
printf "MCR07_PIXEL_FORMAT_LOOKUP_DUMP=passed bytes=1048576 path={tile_pixel_lookup_path}\\n"
end
if $ecx >= 0x10000 && $ecx + 0x714 <= 0x4000000
set $mcr07_palette_input_begin = $ecx + 0x334
set $mcr07_palette_input_end = $ecx + 0x374
set $mcr07_format_fields_begin = $ecx + 0x6fc
set $mcr07_format_fields_end = $ecx + 0x714
dump binary memory {tile_palette_inputs_path} $mcr07_palette_input_begin $mcr07_palette_input_end
dump binary memory {tile_format_fields_path} $mcr07_format_fields_begin $mcr07_format_fields_end
printf "MCR07_RENDER_INPUTS_DUMP=passed palette_input_bytes=64 format_field_bytes=24 paths={tile_palette_inputs_path},{tile_format_fields_path}\\n"
end
set $mcr07_render_tables_dumped = 1
end
disable 6
end
continue
end
break *0x406f50
commands 7
silent
if $mcr07_map_object != 0 && $ecx == $mcr07_map_object + 0x27dc
set $mcr07_pattern = *(unsigned int *)($esp + 4)
set $mcr07_tile_target = *(unsigned int *)($esp + 8)
printf "MCR07_TILE_PATTERN_ENTRY function=0x406f50 helper=%#x pattern=%#x pattern_header=%u target=%#x pitch=%d clip=%d,%d,%d,%d belongs_to_course_map=1\\n", $ecx, $mcr07_pattern, *(unsigned char *)$mcr07_pattern, $mcr07_tile_target, *(int *)($esp + 12), *(int *)($esp + 16), *(int *)($esp + 20), *(int *)($esp + 24), *(int *)($esp + 28)
if $mcr07_pattern >= 0x10000 && $mcr07_pattern + 0x400 <= 0x4000000
dump binary memory {clipped_pattern_path} $mcr07_pattern ($mcr07_pattern + 0x400)
printf "MCR07_TILE_PATTERN_DUMP=passed bytes=1024 path={clipped_pattern_path}\\n"
end
disable 7
end
continue
end
break *0x406f47
commands 8
silent
if $mcr07_map_object != 0 && $esi == $mcr07_map_object + 0x27dc
set $mcr07_decoded_target = *(unsigned int *)($esi + 0x6f4)
set $mcr07_decoded_pitch = *(int *)($esi + 0x6d4) + *(int *)($esi + 0x6e4)
set $mcr07_decoded_width = *(int *)($esi + 0x6dc)
set $mcr07_decoded_height = *(int *)($esi + 0x6e0)
set $mcr07_tile_count = *(unsigned int *)($esi + 0x39c)
set $mcr07_tile_lookup = *(unsigned int *)($esi + 0x394)
printf "MCR07_TILE_RGB565_ENTRY target=%#x pitch_words=%d width=%d height=%d\\n", $mcr07_decoded_target, $mcr07_decoded_pitch, $mcr07_decoded_width, $mcr07_decoded_height
if $mcr07_tile_workspace_dumped == 0
printf "MCR07_TILE_WORKSPACE helper=%#x pattern=%#x output_count=%u lookup=%#x\\n", $esi, *(unsigned int *)($esi + 0x6d0), $mcr07_tile_count, $mcr07_tile_lookup
if $mcr07_tile_count > 0 && $mcr07_tile_count <= 256 && $esi + 0x202 <= 0x4000000
dump binary memory {decoded_samples_path} $esi+2 $esi+0x202
dump binary memory {tile_working_colors_path} $esi+0x3a0 $esi+0x3a0+$mcr07_tile_count*32
printf "MCR07_TILE_WORKSPACE_DUMP=passed samples_bytes=512 working_color_bytes=%u paths={decoded_samples_path},{tile_working_colors_path}\\n", $mcr07_tile_count * 32
else
printf "MCR07_TILE_WORKSPACE_DUMP=layout_outside_bound count=%u helper=%#x\\n", $mcr07_tile_count, $esi
end
if $mcr07_tile_lookup >= 0x10000 && $mcr07_tile_lookup + 0x20000 <= 0x4000000
dump binary memory {tile_lookup_path} $mcr07_tile_lookup $mcr07_tile_lookup+0x20000
printf "MCR07_TILE_LOOKUP_DUMP=passed bytes=131072 path={tile_lookup_path}\\n"
else
printf "MCR07_TILE_LOOKUP_DUMP=pointer_outside_bound pointer=%#x\\n", $mcr07_tile_lookup
end
set $mcr07_tile_workspace_dumped = 1
end
if $mcr07_decoded_target >= 0x10000 && $mcr07_decoded_pitch > 0 && $mcr07_decoded_pitch <= 2048 && $mcr07_decoded_width > 0 && $mcr07_decoded_width <= 256 && $mcr07_decoded_height > 0 && $mcr07_decoded_height <= 256 && $mcr07_decoded_pitch * $mcr07_decoded_height * 2 <= 1048576 && $mcr07_decoded_target + $mcr07_decoded_pitch * $mcr07_decoded_height * 2 <= 0x4000000
dump binary memory {decoded_tile_path} $mcr07_decoded_target ($mcr07_decoded_target + $mcr07_decoded_pitch * $mcr07_decoded_height * 2)
printf "MCR07_TILE_RGB565_DUMP=passed bytes=%u path={decoded_tile_path}\\n", $mcr07_decoded_pitch * $mcr07_decoded_height * 2
end
disable 8
end
continue
end
break *0x406f9b
commands 9
silent
if $mcr07_map_object != 0 && $esi == $mcr07_map_object + 0x27dc
set $mcr07_decoded_target = *(unsigned int *)($esi + 0x6f4)
set $mcr07_decoded_pitch = *(int *)($esi + 0x6d4) + *(int *)($esi + 0x6e4)
set $mcr07_decoded_width = *(int *)($esi + 0x6dc)
set $mcr07_decoded_height = *(int *)($esi + 0x6e0)
printf "MCR07_CLIPPED_TILE_RGB565_ENTRY target=%#x pitch_words=%d width=%d height=%d\\n", $mcr07_decoded_target, $mcr07_decoded_pitch, $mcr07_decoded_width, $mcr07_decoded_height
if $mcr07_decoded_target >= 0x10000 && $mcr07_decoded_pitch > 0 && $mcr07_decoded_pitch <= 2048 && $mcr07_decoded_width > 0 && $mcr07_decoded_width <= 256 && $mcr07_decoded_height > 0 && $mcr07_decoded_height <= 256 && $mcr07_decoded_pitch * $mcr07_decoded_height * 2 <= 1048576 && $mcr07_decoded_target + $mcr07_decoded_pitch * $mcr07_decoded_height * 2 <= 0x4000000
dump binary memory {decoded_tile_path} $mcr07_decoded_target ($mcr07_decoded_target + $mcr07_decoded_pitch * $mcr07_decoded_height * 2)
printf "MCR07_CLIPPED_TILE_RGB565_DUMP=passed bytes=%u path={decoded_tile_path}\\n", $mcr07_decoded_pitch * $mcr07_decoded_height * 2
end
disable 9
end
continue
end
break *0x421913
commands 10
silent
if $mcr07_map_object != 0
shell timeout --signal=TERM --kill-after=1s 5s import -window root -depth 8 "ppm:{entry_capture_path}"
printf "MCR07_ENVIRONMENT_FRAME_CAPTURE path={entry_capture_path}\\n"
detach
quit
else
set $mcr07_frame_flips_without_map = $mcr07_frame_flips_without_map + 1
if $mcr07_frame_flips_without_map == 5
printf "MCR07_ENVIRONMENT_RENDER_PENDING frame_flips=%u; no 0x44bd80 entry observed yet\\n", $mcr07_frame_flips_without_map
shell timeout --signal=TERM --kill-after=1s 5s import -window root -depth 8 "ppm:{fallback_capture_path}"
printf "MCR07_ENVIRONMENT_FRAME_CAPTURE path={fallback_capture_path}\\n"
continue
else
continue
end
end
end
break *0x42171d
commands 11
silent
if $mcr07_map_object != 0 && $mcr07_render_target >= 0x10000 && $mcr07_render_pitch > 0 && $mcr07_render_pitch <= 2048 && $mcr07_render_height > 0 && $mcr07_render_height <= 1024 && $mcr07_render_pitch * $mcr07_render_height * 2 <= 1048576 && $mcr07_render_target + $mcr07_render_pitch * $mcr07_render_height * 2 <= 0x4000000
dump binary memory {course_surface_path} $mcr07_render_target ($mcr07_render_target + $mcr07_render_pitch * $mcr07_render_height * 2)
printf "MCR07_COURSE_RENDER_TARGET pointer=%#x pitch_words=%u height=%u bytes=%u path={course_surface_path}\\n", $mcr07_render_target, $mcr07_render_pitch, $mcr07_render_height, $mcr07_render_pitch * $mcr07_render_height * 2
printf "MCR07_COURSE_RENDER_TARGET_DUMP=passed\\n"
else
printf "MCR07_COURSE_RENDER_TARGET_DUMP=layout_outside_bound pointer=%#x pitch_words=%u height=%u\\n", $mcr07_render_target, $mcr07_render_pitch, $mcr07_render_height
end
disable 11
continue
end
break *0x406bf0
commands 12
silent
printf "MCR07_X87_PALETTE_ENTRY function=0x406bf0 helper=%#x\\n", $ecx
info float
disable 12
continue
end
{point_query_commands}
continue
'''


def selector_state_gdb_commands(port: int, target_row: int, target_slot: int) -> str:
    """Sample the row/slot at the selector's verified lookup callsite."""
    return f'''set pagination off
set confirm off
target remote localhost:{port}
handle SIGSEGV nostop noprint nopass
set $mcr07_selector_last_row = -2147483648
set $mcr07_selector_last_slot = -2147483648
break *0x41ade7
condition 1 (*(int *)($ebp + 0x3054) != $mcr07_selector_last_row) || (*(int *)($ebp + 0x3058) != $mcr07_selector_last_slot)
commands 1
silent
set $mcr07_selector_owner = $ebp
set $mcr07_selector_row = *(int *)($ebp + 0x3054)
set $mcr07_selector_slot = *(int *)($ebp + 0x3058)
printf "MCR07_SELECTOR_LOOKUP owner=%#x row=%d slot=%d returned_course_resource_id=%u\\n", $mcr07_selector_owner, $mcr07_selector_row, $mcr07_selector_slot, $eax
set $mcr07_selector_last_row = $mcr07_selector_row
set $mcr07_selector_last_slot = $mcr07_selector_slot
if $mcr07_selector_row == {target_row} && $mcr07_selector_slot == {target_slot}
printf "MCR07_SELECTOR_TARGET_SAMPLE=passed target_row=%d target_slot=%d\\n", $mcr07_selector_row, $mcr07_selector_slot
detach
quit
end
continue
end
continue
'''


def dynamics_trace_gdb_commands(port: int) -> str:
    """Sample player-driver kinematics and raster-camera arguments at 1 Hz."""
    return f'''set pagination off
set confirm off
target remote localhost:{port}
handle SIGSEGV nostop noprint nopass
set $mcr09_driver_samples = 0
set $mcr09_camera_samples = 0
break *0x42027b
condition 1 ($ebx == $esi + 0x234b8) && ((*(unsigned int *)($esi + 0x16d4) % 120) == 0)
commands 1
silent
set $mcr09_driver_samples = $mcr09_driver_samples + 1
printf "MCR09_DRIVER tick=%u index=0 driver=%#x pos_x=%.17g pos_y=%.17g pos_z=%.17g vel_x=%.17g vel_y=%.17g speed=%.17g heading=%.17g forward_x=%.17g forward_y=%.17g steering=%.9g throttle=%.9g tick_divisor=%d forward_state=%u\\n", *(unsigned int *)($esi + 0x16d4), $ebx, *(double *)($ebx + 0x6f8), *(double *)($ebx + 0x700), *(double *)($ebx + 0x708), *(double *)($ebx + 0x738), *(double *)($ebx + 0x740), *(double *)($ebx + 0x730), *(double *)($ebx + 0x770), *(double *)($ebx + 0x750), *(double *)($ebx + 0x758), *(float *)($ebx + 0x894), *(float *)($ebx + 0x898), *(int *)($ebx + 0x8b8), *(unsigned char *)($ebx + 0x7a5)
if $mcr09_driver_samples >= 18 && $mcr09_camera_samples >= 3
printf "MCR09_DRIVER_TRACE_COMPLETE samples=%u\\n", $mcr09_driver_samples
detach
quit
end
if $mcr09_driver_samples >= 24
printf "MCR09_DRIVER_TRACE_COMPLETE samples=%u camera_samples=%u status=partial\\n", $mcr09_driver_samples, $mcr09_camera_samples
detach
quit
end
continue
end
break *0x421712
condition 2 ((*(unsigned int *)($esi + 0x16d4) % 120) == 0)
commands 2
silent
set $mcr09_camera_samples = $mcr09_camera_samples + 1
printf "MCR09_CAMERA tick=%u selected_course=%u camera_x=%d camera_y=%d render_target=%#x pitch=%d\\n", *(unsigned int *)($esi + 0x16d4), *(unsigned int *)($esi + 0x414b0), *(int *)($esp + 24), *(int *)($esp + 28), *(unsigned int *)$esp, *(int *)($esp + 20)
if $mcr09_driver_samples >= 18 && $mcr09_camera_samples >= 3
printf "MCR09_CAMERA_TRACE_COMPLETE driver_samples=%u camera_samples=%u\\n", $mcr09_driver_samples, $mcr09_camera_samples
detach
quit
end
continue
end
continue
'''


def gdb_commands(
    port: int,
    capture_path: Path,
    surface_dump_path: Path | None = None,
    post_surface_dump_path: Path | None = None,
    post_capture_path: Path | None = None,
    post_flip_capture_path: Path | None = None,
    surface_hint: dict[str, object] | None = None,
    texture_target_xy: tuple[int, int] | None = None,
) -> str:
    if os.environ.get("MCR09_DYNAMICS_TRACE") == "1":
        return dynamics_trace_gdb_commands(port)
    if os.environ.get("MCR08_PROJECTED_BODY_TRACE") == "1":
        return projected_body_snapshot_gdb_commands(port, capture_path.parent)
    if os.environ.get("MCR07_ENVIRONMENT_TRACE") == "1":
        return environment_only_gdb_commands(
            port,
            capture_path.parent,
            trace_point_query=os.environ.get("MCR07_POINT_QUERY_TRACE") == "1",
        )
    if os.environ.get("MCR07_SCENE_ARRAY_TRACE") == "1":
        if os.environ.get("MCR08_SCENE_COMPOSITION_TRACE") == "1":
            return scene_composition_snapshot_gdb_commands(port, capture_path.parent)
        return scene_array_snapshot_gdb_commands(port, capture_path.parent)
    if os.environ.get("MCR07_SCENE_OBJECT_TRACE") == "1":
        return projected_polygon_entry_gdb_commands(port, capture_path.parent)

    entry_target_commands = projected_face_target_dump(
        "ENTRY",
        capture_path.parent / "map-call-entry-projected-face-target.rgb565",
    )
    surface_commands = ""
    if surface_dump_path is not None and surface_hint is not None:
        renderer = int(str(surface_hint["renderer_address"]), 16)
        surface_commands = f'''set $mcr06_renderer = 0x{renderer:x}
set $mcr06_surface = *(unsigned int *)($mcr06_renderer + 0x14c)
set $mcr06_width = *(int *)($mcr06_renderer + 0x150)
set $mcr06_height = *(int *)($mcr06_renderer + 0x154)
set $mcr06_clipped_width = *(int *)($mcr06_renderer + 0x158)
set $mcr06_origin_x = *(int *)($mcr06_renderer + 0x144)
set $mcr06_origin_y = *(int *)($mcr06_renderer + 0x148)
set $mcr06_byte_count = $mcr06_width * $mcr06_height * 2
printf "MCR06_MODE1_SURFACE_ENTRY renderer=%#x pointer=%#x width=%d height=%d clipped_width=%d origin_x=%d origin_y=%d\\n", $mcr06_renderer, $mcr06_surface, $mcr06_width, $mcr06_height, $mcr06_clipped_width, $mcr06_origin_x, $mcr06_origin_y
if $mcr06_surface >= 0x10000 && $mcr06_surface + $mcr06_byte_count <= 0x4000000 && $mcr06_width > 0 && $mcr06_width <= 2048 && $mcr06_height > 0 && $mcr06_height <= 2048 && $mcr06_byte_count <= 4194304 && $mcr06_clipped_width > 0 && $mcr06_clipped_width <= $mcr06_width && $mcr06_clipped_width % 2 == 0 && $mcr06_origin_x >= 0 && $mcr06_origin_x < 640 && $mcr06_origin_y >= 0 && $mcr06_origin_y + $mcr06_height <= 480
dump binary memory {surface_dump_path} $mcr06_surface ($mcr06_surface + $mcr06_byte_count)
printf "MCR06_MODE1_SURFACE_DUMP=passed pointer=%#x bytes=%d width=%d height=%d clipped_width=%d origin_x=%d origin_y=%d\\n", $mcr06_surface, $mcr06_byte_count, $mcr06_width, $mcr06_height, $mcr06_clipped_width, $mcr06_origin_x, $mcr06_origin_y
else
printf "MCR06_MODE1_SURFACE_DUMP=layout_outside_bound\\n"
end
'''
    post_consumer_commands = ""
    if post_surface_dump_path is not None and post_capture_path is not None:
        post_consumer_commands = f'''printf "MCR06_POST_413A10 pc=%#x node=%#x renderer=%#x group=%u\\n", $pc, $mcr06_object_node, $mcr06_object_renderer, $mcr06_object_group
shell timeout --signal=TERM --kill-after=1s 5s import -window root -depth 8 "ppm:{post_capture_path}"
if $mcr06_object_renderer >= 0x10000 && $mcr06_object_renderer + 0x15c <= 0x4000000
set $mcr06_post_surface = *(unsigned int *)($mcr06_object_renderer + 0x14c)
set $mcr06_post_width = *(int *)($mcr06_object_renderer + 0x150)
set $mcr06_post_height = *(int *)($mcr06_object_renderer + 0x154)
set $mcr06_post_clipped_width = *(int *)($mcr06_object_renderer + 0x158)
set $mcr06_post_origin_x = *(int *)($mcr06_object_renderer + 0x144)
set $mcr06_post_origin_y = *(int *)($mcr06_object_renderer + 0x148)
set $mcr06_post_byte_count = $mcr06_post_width * $mcr06_post_height * 2
printf "MCR06_POST_413A10_SURFACE pointer=%#x width=%d height=%d clipped_width=%d origin_x=%d origin_y=%d bytes=%d\\n", $mcr06_post_surface, $mcr06_post_width, $mcr06_post_height, $mcr06_post_clipped_width, $mcr06_post_origin_x, $mcr06_post_origin_y, $mcr06_post_byte_count
if $mcr06_post_surface >= 0x10000 && $mcr06_post_surface + $mcr06_post_byte_count <= 0x4000000 && $mcr06_post_width > 0 && $mcr06_post_width <= 2048 && $mcr06_post_height > 0 && $mcr06_post_height <= 2048 && $mcr06_post_byte_count <= 4194304 && $mcr06_post_clipped_width > 0 && $mcr06_post_clipped_width <= $mcr06_post_width && $mcr06_post_clipped_width % 2 == 0 && $mcr06_post_origin_x >= 0 && $mcr06_post_origin_x < 640 && $mcr06_post_origin_y >= 0 && $mcr06_post_origin_y + $mcr06_post_height <= 480
dump binary memory {post_surface_dump_path} $mcr06_post_surface ($mcr06_post_surface + $mcr06_post_byte_count)
printf "MCR06_POST_413A10_SURFACE_DUMP=passed pointer=%#x bytes=%d width=%d height=%d clipped_width=%d origin_x=%d origin_y=%d\\n", $mcr06_post_surface, $mcr06_post_byte_count, $mcr06_post_width, $mcr06_post_height, $mcr06_post_clipped_width, $mcr06_post_origin_x, $mcr06_post_origin_y
else
printf "MCR06_POST_413A10_SURFACE_DUMP=layout_outside_bound\\n"
end
else
printf "MCR06_POST_413A10_SURFACE_DUMP=renderer_outside_bound\\n"
end
{projected_face_target_dump("POST", post_surface_dump_path.parent / "map-call-post-413a10-projected-face-target.rgb565")}
disable 2
enable 5
continue
'''
    target_not_found_command = ""
    if texture_target_xy is not None:
        target_x, target_y = texture_target_xy
        target_not_found_command = f'''if $mcr06_face_probe_target_found == 0
printf "MCR06_TEXTURE_FACE_TARGET=not_found screen_x={target_x} screen_y={target_y} renderer=%#x\n", $mcr06_object_renderer
end
'''
    run_dir = capture_path.parent
    next_scene_render_capture_path = run_dir / "map-call-next-scene-render-frame.ppm"
    scene_target_dump_path = run_dir / "map-call-scene-target-before-generic.rgb565"
    records_dump_path = run_dir / "map-call-return-records.bin"
    row_pointers_dump_path = run_dir / "map-call-return-row-pointers.bin"
    row_word_counts_dump_path = run_dir / "map-call-return-row-word-counts.bin"
    row_table_bytes = RETURN_ROW_SLOTS * 4
    return_output_commands = f'''if $mcr06_row_pointers >= 0x10000 && $mcr06_row_pointers + {row_table_bytes} <= 0x4000000 && $mcr06_run_count >= 0x10000 && $mcr06_run_count + {row_table_bytes} <= 0x4000000 && $mcr06_records >= 0x10000 && $mcr06_records + {MAX_RETURN_RECORD_BYTES} <= 0x4000000
dump binary memory {row_pointers_dump_path} $mcr06_row_pointers ($mcr06_row_pointers + {row_table_bytes})
dump binary memory {row_word_counts_dump_path} $mcr06_run_count ($mcr06_run_count + {row_table_bytes})
set $mcr06_row_index = 0
set $mcr06_records_end = $mcr06_records
while $mcr06_row_index < {RETURN_ROW_SLOTS}
set $mcr06_row_pointer = *(unsigned int *)($mcr06_row_pointers + $mcr06_row_index * 4)
set $mcr06_row_words = *(unsigned int *)($mcr06_run_count + $mcr06_row_index * 4)
if $mcr06_row_pointer >= $mcr06_records && $mcr06_row_pointer <= $mcr06_records + {MAX_RETURN_RECORD_BYTES} && $mcr06_row_words <= 0x180 && $mcr06_row_pointer + $mcr06_row_words * 2 <= $mcr06_records + {MAX_RETURN_RECORD_BYTES}
if $mcr06_row_pointer + $mcr06_row_words * 2 > $mcr06_records_end
set $mcr06_records_end = $mcr06_row_pointer + $mcr06_row_words * 2
end
end
set $mcr06_row_index = $mcr06_row_index + 1
end
set $mcr06_records_bytes = $mcr06_records_end - $mcr06_records
if $mcr06_records_bytes > 0 && $mcr06_records_bytes <= {MAX_RETURN_RECORD_BYTES}
dump binary memory {records_dump_path} $mcr06_records $mcr06_records_end
printf "MCR06_RETURN_CAPTURE=passed records_bytes=%d row_slots={RETURN_ROW_SLOTS} row_word_count_slot0=%u\\n", $mcr06_records_bytes, *(unsigned int *)$mcr06_run_count
else
printf "MCR06_RETURN_CAPTURE=empty_or_outside_bound bytes=%d\\n", $mcr06_records_bytes
end
else
printf "MCR06_RETURN_CAPTURE=layout_outside_bound\\n"
end
'''
    return f"""set pagination off
set confirm off
target remote localhost:{port}
handle SIGSEGV nostop noprint nopass
set $mcr06_scene_caller_this = 0
set $mcr06_scene_call_return = 0
set $mcr06_scene_target_pointer = 0
set $mcr06_scene_target_pitch_words = 0
set $mcr06_scene_render_call_count = 0
set $mcr06_first_scene_target_pointer = 0
set $mcr06_first_scene_target_pitch_words = 0
set $mcr06_resolve_target_address = 0
set $mcr06_resolve_expected = 0
set $mcr06_flip_target_x = -1
set $mcr06_flip_target_y = -1
set $mcr06_flip_target_word = 0
break *0x{CALL_RETURN_SITE:08x}
commands 1
silent
if $mcr06_run_count >= 0x10000 && $mcr06_run_count + 4 <= 0x4000000
printf \"MCR06_CALL_RETURN return_address=%#x pc=%#x eax=%#x row_word_count_slot0=%u row_word_count_pointer=%#x\\n\", $mcr06_return_address, $pc, $eax, *(unsigned int *)$mcr06_run_count, $mcr06_run_count
else
printf \"MCR06_CALL_RETURN=run_count_pointer_outside_bound address=%#x\\n\", $mcr06_run_count
end
{return_output_commands}
disable 1
continue
end
break *0x{POST_PROJECTED_FACE_RETURN_SITE:08x}
commands 2
silent
{post_consumer_commands}
end
break *0x{SCENE_RENDER_CALL_SITE:08x}
commands 3
silent
set $mcr06_scene_render_call_count = $mcr06_scene_render_call_count + 1
set $mcr06_scene_caller_this = $ecx
set $mcr06_scene_call_return = 0x00421885
set $mcr06_scene_target_pointer = *(unsigned int *)$esp
set $mcr06_scene_target_pitch_words = *(unsigned int *)($esp + 4)
printf "MCR06_SCENE_RENDER_CALLSITE callsite=%#x function=0x423c50 this=%#x return_address=%#x render_target_pointer=%#x target_pitch_words=%u call_count=%u\\n", $pc, $mcr06_scene_caller_this, $mcr06_scene_call_return, $mcr06_scene_target_pointer, $mcr06_scene_target_pitch_words, $mcr06_scene_render_call_count
if $mcr06_scene_render_call_count == 1
set $mcr06_first_scene_target_pointer = $mcr06_scene_target_pointer
set $mcr06_first_scene_target_pitch_words = $mcr06_scene_target_pitch_words
{scene_queue_dump_commands(scene_target_dump_path)}
disable 3
continue
else
if $mcr06_resolve_target_address >= 0x10000 && $mcr06_flip_target_x >= 0 && $mcr06_flip_target_x < $mcr06_scene_target_pitch_words && $mcr06_flip_target_y >= 0 && $mcr06_flip_target_y < 480 && $mcr06_scene_target_pointer >= 0x10000 && $mcr06_scene_target_pitch_words > 0 && $mcr06_scene_target_pointer + $mcr06_scene_target_pitch_words * 480 * 2 <= 0x4000000
set $mcr06_next_scene_target_address = $mcr06_scene_target_pointer + (($mcr06_flip_target_y * $mcr06_scene_target_pitch_words + $mcr06_flip_target_x) * 2)
set $mcr06_next_scene_target_word = *(unsigned short *)$mcr06_next_scene_target_address
printf "MCR06_TEXTURE_PIXEL_AT_NEXT_SCENE_RENDER x=%u y=%u address=%#x word=%#x pitch_words=%u render_target_pointer=%#x previous_render_target_pointer=%#x previous_flip_word=%#x resolve_word=%#x matches_resolve=%u\\n", $mcr06_flip_target_x, $mcr06_flip_target_y, $mcr06_next_scene_target_address, $mcr06_next_scene_target_word, $mcr06_scene_target_pitch_words, $mcr06_scene_target_pointer, $mcr06_first_scene_target_pointer, $mcr06_flip_target_word, $mcr06_resolve_expected, $mcr06_next_scene_target_word == $mcr06_resolve_expected
else
printf "MCR06_TEXTURE_PIXEL_AT_NEXT_SCENE_RENDER=outside_target_bounds address=%#x x=%d y=%d pointer=%#x pitch_words=%u\\n", $mcr06_resolve_target_address, $mcr06_flip_target_x, $mcr06_flip_target_y, $mcr06_scene_target_pointer, $mcr06_scene_target_pitch_words
end
shell timeout --signal=TERM --kill-after=1s 5s import -window root -depth 8 "ppm:{next_scene_render_capture_path}"
printf "MCR06_NEXT_SCENE_RENDER_FRAME_CAPTURE=attempted path={next_scene_render_capture_path}\\n"
disable 3
detach
quit
end
end
break *0x{FUNCTION_ENTRY:08x}
commands 4
silent
printf \"MCR06_CALL_ENTRY eip=%#x ecx=%#x esp=%#x a1=%#x a2=%#x a3=%#x a4=%#x a5=%#x a6=%#x a7=%#x a8=%#x\\n\", $eip, $ecx, $esp, *(unsigned int *)($esp + 4), *(unsigned int *)($esp + 8), *(unsigned int *)($esp + 12), *(unsigned int *)($esp + 16), *(unsigned int *)($esp + 20), *(unsigned int *)($esp + 24), *(unsigned int *)($esp + 28), *(unsigned int *)($esp + 32)
set $mcr06_scene_this = $esi
set $mcr06_object_node = $edi
if $mcr06_scene_this >= 0x10000 && $mcr06_scene_this + 0x418 <= 0x4000000 && $mcr06_object_node >= 0x10000 && $mcr06_object_node + 0x18 <= 0x4000000
set $mcr06_object_renderer = *(unsigned int *)($mcr06_object_node + 0x14)
set $mcr06_object_group = *(unsigned char *)($mcr06_object_node + 0x0c)
set $mcr06_scene_map = *(unsigned int *)($mcr06_scene_this + 0x414)
printf \"MCR06_CALL_OWNER scene_this=%#x scene_map=%#x node=%#x renderer=%#x group=%u\\n\", $mcr06_scene_this, $mcr06_scene_map, $mcr06_object_node, $mcr06_object_renderer, $mcr06_object_group
else
printf \"MCR06_CALL_OWNER=pointer_outside_bound scene_this=%#x node=%#x\\n\", $mcr06_scene_this, $mcr06_object_node
end
set $mcr06_return_address = *(unsigned int *)$esp
set $mcr06_records = *(unsigned int *)($esp + 4)
set $mcr06_row_pointers = *(unsigned int *)($esp + 8)
set $mcr06_scratch = *(unsigned int *)($esp + 12)
set $mcr06_run_count = *(unsigned int *)($esp + 20)
printf \"MCR06_CALL_RETURN_PC address=%#x\\n\", $mcr06_return_address
set $mcr06_rect = *(unsigned int *)($esp + 24)
printf \"MCR06_RECT ptr=%#x x0=%d y0=%d x1=%d y1=%d\\n\", $mcr06_rect, *(int *)$mcr06_rect, *(int *)($mcr06_rect + 4), *(int *)($mcr06_rect + 8), *(int *)($mcr06_rect + 12)
shell timeout --signal=TERM --kill-after=1s 5s import -window root -depth 8 \"ppm:{capture_path}\"
{surface_commands}
{entry_target_commands}
printf "MCR06_SCENE_RENDER_TARGET_CORRELATION caller_this=%#x return_address=%#x render_target_pointer=%#x target_pitch_words=%u helper_scene=%#x renderer_target_pointer=%#x renderer_pitch_words=%u scene_matches=%u target_matches=%u pitch_matches=%u\\n", $mcr06_scene_caller_this, $mcr06_scene_call_return, $mcr06_scene_target_pointer, $mcr06_scene_target_pitch_words, $mcr06_scene_this, $mcr06_entry_target, $mcr06_entry_pitch, $mcr06_scene_caller_this == $mcr06_scene_this, $mcr06_scene_target_pointer == $mcr06_entry_target, $mcr06_scene_target_pitch_words == $mcr06_entry_pitch
disable 4
enable 6
enable 7
enable 8
continue
end
break *0x{DIRECTDRAW_FLIP_RETURN_SITE:08x}
commands 5
silent
{target_not_found_command}set $mcr06_flip_manager = $ebp
if $mcr06_flip_manager >= 0x10000 && $mcr06_flip_manager + 0x38 <= 0x4000000
set $mcr06_flip_surface_com = *(unsigned int *)($mcr06_flip_manager + 0x18)
set $mcr06_lock_surface_com = *(unsigned int *)($mcr06_flip_manager + 0x1c)
set $mcr06_other_surface_com = *(unsigned int *)($mcr06_flip_manager + 0x20)
set $mcr06_unlocked_surface_com = *(unsigned int *)($mcr06_flip_manager + 0x34)
printf "MCR06_DIRECTDRAW_SURFACE_CHAIN manager=%#x flip_surface_com=%#x lock_surface_com=%#x other_surface_com=%#x current_unlock_surface_com=%#x render_target_pointer=%#x flip_equals_lock=%u flip_equals_other=%u\\n", $mcr06_flip_manager, $mcr06_flip_surface_com, $mcr06_lock_surface_com, $mcr06_other_surface_com, $mcr06_unlocked_surface_com, $mcr06_scene_target_pointer, $mcr06_flip_surface_com == $mcr06_lock_surface_com, $mcr06_flip_surface_com == $mcr06_other_surface_com
else
printf "MCR06_DIRECTDRAW_SURFACE_CHAIN=manager_outside_bound manager=%#x\\n", $mcr06_flip_manager
end
printf "MCR06_DIRECTDRAW_FLIP_RETURN pc=%#x return_site=0x421913 flip_call_site=0x42190e wrapper=0x441650 wrapper_return_eax=%#x\\n", $pc, $eax
if $mcr06_resolve_target_address >= $mcr06_scene_target_pointer && $mcr06_scene_target_pointer >= 0x10000 && $mcr06_scene_target_pitch_words > 0 && $mcr06_resolve_target_address + 2 <= $mcr06_scene_target_pointer + $mcr06_scene_target_pitch_words * 480 * 2
set $mcr06_flip_target_offset = $mcr06_resolve_target_address - $mcr06_scene_target_pointer
set $mcr06_flip_target_x = ($mcr06_flip_target_offset % ($mcr06_scene_target_pitch_words * 2)) / 2
set $mcr06_flip_target_y = $mcr06_flip_target_offset / ($mcr06_scene_target_pitch_words * 2)
set $mcr06_flip_target_word = *(unsigned short *)$mcr06_resolve_target_address
printf "MCR06_TEXTURE_PIXEL_AT_FLIP_RETURN address=%#x x=%u y=%u render_target_pointer=%#x word=%#x resolve_word=%#x matches_resolve=%u\\n", $mcr06_resolve_target_address, $mcr06_flip_target_x, $mcr06_flip_target_y, $mcr06_scene_target_pointer, $mcr06_flip_target_word, $mcr06_resolve_expected, $mcr06_flip_target_word == $mcr06_resolve_expected
else
printf "MCR06_TEXTURE_PIXEL_AT_FLIP_RETURN=outside_scene_render_target address=%#x render_target_pointer=%#x pitch_words=%u\\n", $mcr06_resolve_target_address, $mcr06_scene_target_pointer, $mcr06_scene_target_pitch_words
end
shell timeout --signal=TERM --kill-after=1s 5s import -window root -depth 8 "ppm:{post_flip_capture_path}"
disable 5
enable 3
continue
end
disable 5
break *0x{DIRECTDRAW_BLTFAST_CALL_SITE:08x}
commands 6
silent
set $mcr06_bltfast_wrapper = $esi
set $mcr06_bltfast_this = *(unsigned int *)$esp
set $mcr06_bltfast_x = *(unsigned int *)($esp + 4)
set $mcr06_bltfast_y = *(unsigned int *)($esp + 8)
set $mcr06_bltfast_source = *(unsigned int *)($esp + 12)
set $mcr06_bltfast_flags = *(unsigned int *)($esp + 20)
if $mcr06_bltfast_wrapper >= 0x10000 && $mcr06_bltfast_wrapper + 0x24 <= 0x4000000
set $mcr06_bltfast_slot18 = *(unsigned int *)($mcr06_bltfast_wrapper + 0x18)
set $mcr06_bltfast_slot1c = *(unsigned int *)($mcr06_bltfast_wrapper + 0x1c)
set $mcr06_bltfast_slot20 = *(unsigned int *)($mcr06_bltfast_wrapper + 0x20)
printf "MCR06_BLTFAST_CALL pc=%#x wrapper=%#x wrapper_slot18=%#x wrapper_slot1c=%#x wrapper_slot20=%#x surface_this=%#x x=%u y=%u source_surface=%#x flags=%#x\\n", $pc, $mcr06_bltfast_wrapper, $mcr06_bltfast_slot18, $mcr06_bltfast_slot1c, $mcr06_bltfast_slot20, $mcr06_bltfast_this, $mcr06_bltfast_x, $mcr06_bltfast_y, $mcr06_bltfast_source, $mcr06_bltfast_flags
else
printf "MCR06_BLTFAST_CALL=wrapper_outside_bound pc=%#x wrapper=%#x\\n", $pc, $mcr06_bltfast_wrapper
end
disable 6
enable 13
continue
end
disable 6
break *0x{DIRECTDRAW_BLT_CALL_SITE:08x}
commands 7
silent
set $mcr06_blt_wrapper = $esi
set $mcr06_blt_this = *(unsigned int *)$esp
set $mcr06_blt_arg2 = *(unsigned int *)($esp + 4)
set $mcr06_blt_arg3 = *(unsigned int *)($esp + 8)
set $mcr06_blt_arg4 = *(unsigned int *)($esp + 12)
set $mcr06_blt_arg5 = *(unsigned int *)($esp + 16)
set $mcr06_blt_arg6 = *(unsigned int *)($esp + 20)
if $mcr06_blt_wrapper >= 0x10000 && $mcr06_blt_wrapper + 0x24 <= 0x4000000
set $mcr06_blt_slot18 = *(unsigned int *)($mcr06_blt_wrapper + 0x18)
set $mcr06_blt_slot1c = *(unsigned int *)($mcr06_blt_wrapper + 0x1c)
set $mcr06_blt_slot20 = *(unsigned int *)($mcr06_blt_wrapper + 0x20)
printf "MCR06_BLT_CALL pc=%#x wrapper=%#x wrapper_slot18=%#x wrapper_slot1c=%#x wrapper_slot20=%#x surface_this=%#x arg2=%#x arg3=%#x arg4=%#x arg5=%#x arg6=%#x\\n", $pc, $mcr06_blt_wrapper, $mcr06_blt_slot18, $mcr06_blt_slot1c, $mcr06_blt_slot20, $mcr06_blt_this, $mcr06_blt_arg2, $mcr06_blt_arg3, $mcr06_blt_arg4, $mcr06_blt_arg5, $mcr06_blt_arg6
else
printf "MCR06_BLT_CALL=wrapper_outside_bound pc=%#x wrapper=%#x\\n", $pc, $mcr06_blt_wrapper
end
disable 7
continue
end
disable 7
{textured_face_trace_breakpoints(texture_target_xy)}
break *0x{DIRECTDRAW_BLTFAST_RETURN_SITE:08x}
commands 13
silent
if $mcr06_resolve_target_address >= 0x10000 && $mcr06_resolve_target_address + 2 <= 0x4000000
set $mcr06_bltfast_target_word = *(unsigned short *)$mcr06_resolve_target_address
printf "MCR06_BLTFAST_RETURN pc=%#x hresult=%#x destination_surface=%#x source_surface=%#x x=%u y=%u target_address=%#x target_word=%#x resolve_word=%#x target_matches_resolve=%u\\n", $pc, $eax, $mcr06_bltfast_this, $mcr06_bltfast_source, $mcr06_flip_target_x, $mcr06_flip_target_y, $mcr06_resolve_target_address, $mcr06_bltfast_target_word, $mcr06_resolve_expected, $mcr06_bltfast_target_word == $mcr06_resolve_expected
else
printf "MCR06_BLTFAST_RETURN=target_outside_bound pc=%#x hresult=%#x destination_surface=%#x source_surface=%#x target_address=%#x\\n", $pc, $eax, $mcr06_bltfast_this, $mcr06_bltfast_source, $mcr06_resolve_target_address
end
shell timeout --signal=TERM --kill-after=1s 5s import -window root -depth 8 "ppm:{capture_path.parent / 'map-call-post-bltfast-return-frame.ppm'}"
printf "MCR06_BLTFAST_RETURN_FRAME_CAPTURE=attempted path={capture_path.parent / 'map-call-post-bltfast-return-frame.ppm'}\\n"
disable 13
continue
end
disable 13
set $mcr07_lock_result_count = 0
break *0x421712
commands 14
silent
printf "MCR07_COURSE_TILE_CALLSITE site=0x421712 owner=%#x course_object=%#x selected_course_resource_raw=%#x target=%#x x0=%d y0=%d x1=%d y1=%d pitch=%d camera_x=%d camera_y=%d\\n", $esi, $esi + 0x44c0, *(unsigned int *)($esi + 0x414b0), *(unsigned int *)$esp, *(int *)($esp + 4), *(int *)($esp + 8), *(int *)($esp + 12), *(int *)($esp + 16), *(int *)($esp + 20), *(int *)($esp + 24), *(int *)($esp + 28)
disable 14
continue
end
break *0x421768
commands 15
silent
printf "MCR07_COURSE_TILE_CALLSITE site=0x421768 owner=%#x course_object=%#x selected_course_resource_raw=%#x target=%#x x0=%d y0=%d x1=%d y1=%d pitch=%d camera_x=%d camera_y=%d\\n", $esi, $esi + 0x44c0, *(unsigned int *)($esi + 0x414b0), *(unsigned int *)$esp, *(int *)($esp + 4), *(int *)($esp + 8), *(int *)($esp + 12), *(int *)($esp + 16), *(int *)($esp + 20), *(int *)($esp + 24), *(int *)($esp + 28)
disable 15
continue
end
break *0x4216ee
commands 16
silent
printf "MCR07_COURSE_TILE_GATE site=0x4216ee owner=%#x course_object=%#x selected_course_resource_raw=%#x loop_count=%u return_al=%u\\n", $esi, $esi + 0x44c0, *(unsigned int *)($esi + 0x414b0), *(unsigned int *)($esi + 0x41000), $al
disable 16
continue
end
break *0x421744
commands 17
silent
printf "MCR07_COURSE_TILE_GATE site=0x421744 owner=%#x course_object=%#x selected_course_resource_raw=%#x loop_count=%u return_al=%u\\n", $esi, $esi + 0x44c0, *(unsigned int *)($esi + 0x414b0), *(unsigned int *)($esi + 0x41000), $al
disable 17
continue
end
break *0x4418c0
commands 18
silent
set $mcr07_tile_helper_return = *(unsigned int *)$esp
if $mcr07_tile_helper_return == 0x4216ee
set $mcr07_tile_index = *(unsigned int *)($esp + 4)
printf "MCR07_COURSE_TILE_HELPER site=0x4418c0 caller=%#x helper=%#x index=%u slot_3c8=%#x slot_3b8=%#x\\n", $mcr07_tile_helper_return, $ecx, $mcr07_tile_index, *(unsigned int *)($ecx + $mcr07_tile_index * 4 + 0x3c8), *(unsigned int *)($ecx + $mcr07_tile_index * 4 + 0x3b8)
disable 18
end
continue
end
break *0x441960
commands 19
silent
set $mcr07_tile_helper_return = *(unsigned int *)$esp
if $mcr07_tile_helper_return == 0x421744
set $mcr07_tile_index = *(unsigned int *)($esp + 4)
printf "MCR07_COURSE_TILE_HELPER site=0x441960 caller=%#x helper=%#x index=%u slot_3b8=%#x slot_3c8=%#x\\n", $mcr07_tile_helper_return, $ecx, $mcr07_tile_index, *(unsigned int *)($ecx + $mcr07_tile_index * 4 + 0x3b8), *(unsigned int *)($ecx + $mcr07_tile_index * 4 + 0x3c8)
disable 19
end
continue
end
break *0x4413e0
commands 20
silent
set $mcr07_lock_return_site = *(unsigned int *)($esp + 0x8c)
if $mcr07_lock_return_site == 0x441950 || $mcr07_lock_return_site == 0x441a28
set $mcr07_lock_result_count = $mcr07_lock_result_count + 1
printf "MCR07_DDRAW_LOCK_RESULT count=%u hresult=%#x surface=%#x wrapper_return=%#x\\n", $mcr07_lock_result_count, $eax, $edi, $mcr07_lock_return_site
if $mcr07_lock_result_count >= 2
disable 20
end
end
continue
end
continue
"""


def main() -> int:
    environment_only = os.environ.get("MCR07_ENVIRONMENT_TRACE") == "1"
    scene_array_trace = os.environ.get("MCR07_SCENE_ARRAY_TRACE") == "1"
    projected_body_trace = os.environ.get("MCR08_PROJECTED_BODY_TRACE") == "1"
    dynamics_trace = os.environ.get("MCR09_DYNAMICS_TRACE") == "1"
    scene_composition_trace = (
        os.environ.get("MCR08_SCENE_COMPOSITION_TRACE") == "1"
    )
    scene_object_trace = os.environ.get("MCR07_SCENE_OBJECT_TRACE") == "1"
    point_query_trace = os.environ.get("MCR07_POINT_QUERY_TRACE") == "1"
    if scene_array_trace and (environment_only or scene_object_trace):
        raise RuntimeError("scene-array tracing cannot be combined with another MCR07 trace")
    if projected_body_trace and (environment_only or scene_array_trace or scene_object_trace):
        raise RuntimeError("MCR-08 projected-body tracing is an exclusive GDB mode")
    if scene_composition_trace and not scene_array_trace:
        raise RuntimeError("MCR-08 scene composition tracing requires scene-array tracing")
    if projected_body_trace and scene_composition_trace:
        raise RuntimeError("MCR-08 projected-body tracing cannot be combined with scene-composition tracing")
    if dynamics_trace and (
        environment_only or scene_array_trace or projected_body_trace or scene_object_trace
    ):
        raise RuntimeError("MCR-09 dynamics tracing is an exclusive GDB mode")
    if point_query_trace and not environment_only:
        raise RuntimeError("point-to-face query tracing requires MCR07_ENVIRONMENT_TRACE=1")
    selector_state_trace = len(sys.argv) == 4 and sys.argv[1] == "--selector-state"
    selector_target_row = int(sys.argv[2]) if selector_state_trace else None
    selector_target_slot = int(sys.argv[3]) if selector_state_trace else None
    if selector_state_trace and (
        selector_target_row not in range(8) or selector_target_slot not in range(10)
    ):
        raise SystemExit("selector target row must be 0-7 and slot must be 0-9")
    active_clock_gate = len(sys.argv) == 3 and sys.argv[1] == "--active-clock-gate"
    environment_before_race = (
        len(sys.argv) == 3 and sys.argv[1] == "--environment-before-race"
    )
    if selector_state_trace:
        gate_timeout = 45
    else:
        timeout_argument = (
            sys.argv[2]
            if active_clock_gate or environment_before_race
            else sys.argv[1]
            if len(sys.argv) == 2
            else ""
        )
        if not re.fullmatch(r"[1-9][0-9]*", timeout_argument):
            raise SystemExit(
                "usage: mcr03-winedbg-map-call.py "
                "[--active-clock-gate|--environment-before-race] GATE_TIMEOUT_SECONDS"
            )
        gate_timeout = int(timeout_argument)
        if not 1 <= gate_timeout <= 60:
            raise SystemExit("race-start gate timeout must be from 1 through 60 seconds")

    if not re.fullmatch(r":[0-9]+", os.environ.get("DISPLAY", "")):
        raise SystemExit("expected the runner's private numbered X11 display")
    authority = os.environ.get("XAUTHORITY", "")
    if not authority or not os.path.isfile(authority):
        raise SystemExit("expected the runner's isolated Xauthority file")
    if not os.environ.get("WINEPREFIX") or not os.environ.get("MCR03_RUN_DIR"):
        raise SystemExit("expected the dedicated Wine prefix and per-run directory")

    gate_helpers = load_race_gate_helpers()
    if environment_before_race:
        print(
            "MCR07_ENVIRONMENT_PRE_RACE_ATTACH "
            f"wait_seconds={gate_timeout}; attaching before the course scene"
        )
    elif selector_state_trace:
        print(
            "MCR07_SELECTOR_STATE_ATTACH "
            f"target_row={selector_target_row} target_slot={selector_target_slot}; "
            "sampling the selector lookup during the scheduled UI route"
        )
    elif active_clock_gate:
        clock_elapsed, clock_changes = gate_helpers.wait_for_active_race_clock(
            gate_timeout
        )
        print(
            "MCR06_ACTIVE_RACE_CLOCK_GATE "
            f"elapsed={clock_elapsed:.2f}s clock_changes={clock_changes}; "
            "race-start lamps already cleared; no input sent"
        )
    else:
        gate_helpers.RACE_CLOCK_TIMEOUT_SECONDS = min(20, gate_timeout)
        elapsed, green_pixels, clock_elapsed, clock_changes = (
            gate_helpers.wait_for_race_start(gate_timeout)
        )
        print(
            "MCR06_ACTIVE_RACE_GATE "
            f"elapsed={elapsed:.2f}s green_pixels={green_pixels} "
            f"clock_elapsed={clock_elapsed:.2f}s clock_changes={clock_changes}; "
            "no input sent"
        )

    run_dir = Path(os.environ["MCR03_RUN_DIR"])
    surface_hint = wait_for_surface_hint(run_dir, 3.0) if active_clock_gate else None
    texture_target_xy = None
    texture_target_request_path = run_dir / "map-call-face-target-request.json"
    if texture_target_request_path.is_file():
        request = json.loads(texture_target_request_path.read_text(encoding="utf-8"))
        screen_xy = request.get("screen_xy") if isinstance(request, dict) else None
        if (
            not isinstance(screen_xy, list)
            or len(screen_xy) != 2
            or any(isinstance(value, bool) or not isinstance(value, int) for value in screen_xy)
            or not (0 <= screen_xy[0] < 640 and 0 <= screen_xy[1] < 480)
        ):
            raise RuntimeError("map-call face target request is malformed or outside 640x480")
        texture_target_xy = (screen_xy[0], screen_xy[1])
        print(
            "MCR06_TEXTURE_FACE_TARGET_REQUESTED "
            f"screen_x={screen_xy[0]} screen_y={screen_xy[1]}"
        )
    if surface_hint is not None:
        hint_used_path = run_dir / "map-call-mode1-surface-hint-used.json"
        hint_used_path.write_text(json.dumps(surface_hint, indent=2) + "\n", encoding="utf-8")
        hint_used_path.chmod(0o600)
        print(
            "MCR06_MODE1_SURFACE_HINT "
            f"renderer={surface_hint['renderer_address']} "
            f"pointer={surface_hint['surface_pointer']} "
            f"bytes={surface_hint['byte_count']} "
            f"width={surface_hint['surface_width']} height={surface_hint['surface_height']} "
            f"source_second={surface_hint['source_capture_second']} "
            f"source_screenshot_sha256={surface_hint['source_screenshot_sha256']}"
        )
    elif active_clock_gate:
        print("MCR06_MODE1_SURFACE_HINT=unavailable; continuing with call-entry capture")

    winedbg = shutil.which("winedbg")
    gdb = shutil.which("gdb")
    if winedbg is None or gdb is None:
        raise RuntimeError("winedbg and gdb are required for call-entry capture")
    wpid, process_line = find_game_wpid(winedbg)
    print(f"MCR06_TARGET_WPID={wpid} {process_line}")

    with socket.socket() as port_probe:
        port_probe.bind(("127.0.0.1", 0))
        port = port_probe.getsockname()[1]

    server = subprocess.Popen(
        [winedbg, "--gdb", "--no-start", "--port", str(port), f"0x{wpid}"],
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        bufsize=1,
    )
    commands_path = run_dir / "tmp" / (
        "mcr09-dynamics.gdb" if dynamics_trace
        else "mcr07-selector-state.gdb" if selector_state_trace
        else "mcr06-map-call.gdb"
    )
    capture_path = run_dir / "map-call-entry-frame.ppm"
    surface_dump_path = run_dir / "map-call-entry-mode1-surface.rgb565"
    post_capture_path = run_dir / "map-call-post-413a10-frame.ppm"
    post_flip_capture_path = run_dir / "map-call-post-flip-frame.ppm"
    post_surface_dump_path = run_dir / "map-call-post-413a10-mode1-surface.rgb565"
    entry_target_dump_path = run_dir / "map-call-entry-projected-face-target.rgb565"
    post_target_dump_path = run_dir / "map-call-post-413a10-projected-face-target.rgb565"
    gdb_log_path = run_dir / (
        "mcr09-dynamics-gdb.log" if dynamics_trace
        else "selector-state-gdb.log" if selector_state_trace
        else "map-call-gdb.log"
    )
    capture_path.unlink(missing_ok=True)
    post_capture_path.unlink(missing_ok=True)
    post_flip_capture_path.unlink(missing_ok=True)
    if surface_hint is not None:
        surface_dump_path.write_bytes(b"")
        surface_dump_path.chmod(0o600)
    else:
        surface_dump_path.unlink(missing_ok=True)
    post_surface_dump_path.write_bytes(b"")
    post_surface_dump_path.chmod(0o600)
    for target_path in (entry_target_dump_path, post_target_dump_path):
        target_path.write_bytes(b"")
        target_path.chmod(0o600)
    for output_path in (
        run_dir / "map-call-return-records.bin",
        run_dir / "map-call-return-row-pointers.bin",
        run_dir / "map-call-return-row-word-counts.bin",
    ):
        output_path.write_bytes(b"")
        output_path.chmod(0o600)
    commands = (
        selector_state_gdb_commands(
            port,
            selector_target_row,
            selector_target_slot,
        )
        if selector_state_trace
        else gdb_commands(
            port,
            capture_path,
            surface_dump_path if surface_hint is not None else None,
            post_surface_dump_path,
            post_capture_path,
            post_flip_capture_path,
            surface_hint=surface_hint,
            texture_target_xy=texture_target_xy,
        )
    )
    commands_path.write_text(commands, encoding="utf-8")
    commands_path.chmod(0o600)
    time.sleep(0.25)
    if server.poll() is not None:
        server_output = server.stdout.read() if server.stdout else ""
        raise RuntimeError(
            f"WineDbg GDB proxy exited before attach ({server.returncode}): {server_output.strip()}"
        )

    try:
        try:
            with gdb_log_path.open("w", encoding="utf-8") as gdb_log:
                result = subprocess.run(
                    [gdb, "-q", "-nx", "-batch", "-x", str(commands_path)],
                    check=False,
                    stdout=gdb_log,
                    stderr=subprocess.STDOUT,
                    text=True,
                    timeout=(
                        90
                        if projected_body_trace
                        else 45
                        if dynamics_trace
                        else 45
                        if selector_state_trace
                        else 65
                        if environment_only
                        else 35
                        if texture_target_xy is not None
                        else 30
                    ),
                )
        except subprocess.TimeoutExpired as error:
            output = gdb_log_path.read_text(errors="replace")
            print("MCR06_GDB_CAPTURE_BEGIN")
            print(output.rstrip())
            print("MCR06_GDB_CAPTURE_END")
            if selector_state_trace and "MCR07_SELECTOR_LOOKUP " in output:
                print(
                    "MCR07_SELECTOR_TRACE_CAPTURE=partial; bounded wait ended "
                    "before the requested row/slot was observed"
                )
                return 0
            if environment_only and "MCR07_ENVIRONMENT_RENDER_PENDING " in output:
                print(
                    "MCR07_ENVIRONMENT_TRACE_CAPTURE=partial; bounded wait ended "
                    "without a course tile entry"
                )
                if point_query_trace:
                    print("MCR07_POINT_FACE_QUERY=not_observed_before_bounded_wait")
                return 0
            raise RuntimeError(f"bounded GDB call-entry capture timed out: {error}") from error
        output = gdb_log_path.read_text(errors="replace")
        print("MCR06_GDB_CAPTURE_BEGIN")
        print(output.rstrip())
        print("MCR06_GDB_CAPTURE_END")
        if dynamics_trace:
            driver_samples = sum(
                line.startswith("MCR09_DRIVER tick=")
                for line in output.splitlines()
            )
            camera_samples = sum(
                line.startswith("MCR09_CAMERA tick=")
                for line in output.splitlines()
            )
            if driver_samples == 0:
                if result.returncode != 0:
                    raise RuntimeError(
                        f"GDB MCR-09 dynamics trace exited {result.returncode} before a driver sample"
                    )
                raise RuntimeError("GDB detached without a live driver-state sample")
            if result.returncode != 0:
                raise RuntimeError(
                    f"GDB MCR-09 dynamics trace exited {result.returncode} after sampling"
                )
            print(
                "MCR09_DYNAMICS_TRACE_CAPTURE=passed "
                f"driver_samples={driver_samples} camera_samples={camera_samples}"
            )
            return 0
        if selector_state_trace:
            if "MCR07_SELECTOR_TARGET_SAMPLE=passed " not in output:
                if result.returncode != 0:
                    raise RuntimeError(
                        f"GDB selector-state trace exited {result.returncode} "
                        "before the requested row/slot was observed"
                    )
                if "MCR07_SELECTOR_LOOKUP " in output:
                    print(
                        "MCR07_SELECTOR_TRACE_CAPTURE=partial; lookup samples "
                        "were recorded but the requested row/slot was not reached"
                    )
                    return 0
                raise RuntimeError(
                    "GDB detached without observing the selector lookup call"
                )
            if result.returncode != 0:
                raise RuntimeError(
                    f"GDB selector-state trace exited {result.returncode} after detach"
                )
            print(
                "MCR07_SELECTOR_TRACE_CAPTURE=passed; the live owner row and slot "
                "matched the requested state at the selector lookup return"
            )
            return 0
        if scene_array_trace:
            if "MCR07_SCENE_ARRAY_SNAPSHOT=passed" not in output:
                if result.returncode != 0:
                    raise RuntimeError(
                        "GDB scene-array snapshot exited before capturing the generic scene boundary"
                    )
                raise RuntimeError(
                    "GDB detached without completing the bounded scene-array snapshot"
                )
            if result.returncode != 0:
                raise RuntimeError(
                    "GDB scene-array snapshot exited after its detach marker"
                )
            print(
                "MCR07_SCENE_ARRAY_SNAPSHOT=passed; projected scene arrays were captured at VA 0x421880"
            )
            for category, _, _, stride in (
                ("type0", 0x0A54, 0xDEDC, 0x2C),
                ("type1", 0x1B84, 0xDEE0, 0x1C),
                ("type2", 0x88E4, 0xDEE4, 0x1C),
                ("type3", 0x91A4, 0xDEE8, 0x28),
                ("type4", 0xD024, 0xDEEC, 0x1C),
            ):
                artifact_path = run_dir / f"mcr07-scene-array-{category}.bin"
                if artifact_path.is_file():
                    artifact_path.chmod(0o600)
                    print(
                        "MCR07_SCENE_ARRAY_ARTIFACT "
                        f"category={category} path={artifact_path} "
                        f"bytes={artifact_path.stat().st_size} stride={stride} "
                        f"sha256={hashlib.sha256(artifact_path.read_bytes()).hexdigest()}"
                    )
            for artifact_name in (
                "mcr08-scene-view-matrix-f32.bin",
                "mcr08-scene-view-offset-f32.bin",
                "mcr08-vehicle-matrix-184-f32.bin",
                "mcr08-vehicle-matrix-1c4-f32.bin",
                "mcr08-vehicle-matrix-204-f32.bin",
                "mcr08-vehicle-matrix-244-f32.bin",
                "mcr08-composed-frame.ppm",
            ):
                artifact_path = run_dir / artifact_name
                if artifact_path.is_file():
                    artifact_path.chmod(0o600)
                    print(
                        "MCR08_SCENE_ARTIFACT "
                        f"name={artifact_name} bytes={artifact_path.stat().st_size} "
                        f"sha256={hashlib.sha256(artifact_path.read_bytes()).hexdigest()}"
                    )
            return 0
        if projected_body_trace:
            if "MCR08_PROJECTED_BODY_RETURN " not in output:
                if result.returncode != 0:
                    raise RuntimeError(
                        f"GDB projected-body trace exited {result.returncode} before capture"
                    )
                raise RuntimeError("GDB detached without reaching FUN_00413700 return")
            visible_line = next(
                line for line in output.splitlines()
                if line.startswith("MCR08_PROJECTED_BODY_RETURN ")
            )
            visible = "visible=1" in visible_line
            if visible and "MCR08_BODY_FACE_CALL_CAPTURE=passed" not in output:
                raise RuntimeError(
                    "FUN_00413700 returned visible but GDB missed the following FUN_004137a0 call"
                )
            if visible and "MCR08_BODY_FACE_POST_CAPTURE=passed" not in output:
                raise RuntimeError("GDB missed the post-face return boundary")
            if result.returncode != 0:
                raise RuntimeError(
                    f"GDB projected-body trace exited {result.returncode} after capture"
                )
            artifact_paths = (
                run_dir / "mcr08-projected-body-vertices.bin",
                run_dir / "mcr08-projected-body-vertices-before-faces.bin",
                run_dir / "mcr08-body-directdraw-rows190-249-at-13700-return.rgb565",
                run_dir / "mcr08-body-intermediate-at-13700-return.rgb565",
                run_dir / "mcr08-body-directdraw-rows190-249-before-faces.rgb565",
                run_dir / "mcr08-body-directdraw-rows190-249-after-faces.rgb565",
                run_dir / "mcr08-body-intermediate-before-faces.rgb565",
                run_dir / "mcr08-body-intermediate-after-faces.rgb565",
                run_dir / "mcr08-body-wheel-renderer-state.bin",
                *(run_dir / f"mcr08-body-matrix-{offset:x}.bin" for offset in (0x184, 0x1C4, 0x204, 0x244)),
            )
            print(
                "MCR08_PROJECTED_BODY_TRACE_CAPTURE=passed "
                f"visible={int(visible)} face_call={int('MCR08_BODY_FACE_CALL_CAPTURE=passed' in output)}"
            )
            for artifact_path in artifact_paths:
                if artifact_path.is_file():
                    artifact_path.chmod(0o600)
                    print(
                        "MCR08_PROJECTED_BODY_ARTIFACT "
                        f"name={artifact_path.name} bytes={artifact_path.stat().st_size} "
                        f"sha256={hashlib.sha256(artifact_path.read_bytes()).hexdigest()}"
                    )
            return 0
        if environment_only:
            if point_query_trace and "MCR07_POINT_FACE_QUERY_ENTRY " in output:
                if "MCR07_POINT_FACE_QUERY_CAPTURE=entry_only;" not in output:
                    raise RuntimeError(
                        "GDB observed the point-to-face query entry but did not "
                        "complete the bounded entry-only detach"
                    )
                if result.returncode != 0:
                    raise RuntimeError(
                        "GDB point-to-face entry capture exited "
                        f"{result.returncode} after the detach marker"
                    )
                print(
                    "MCR07_POINT_FACE_QUERY_CAPTURE=passed; entry state recorded "
                    "and target resumed after debugger detach"
                )
                return 0
            frame_capture = "MCR07_ENVIRONMENT_FRAME_CAPTURE " in output
            map_entry = "MCR07_ENVIRONMENT_RENDER_ENTRY " in output
            tile_entry = "MCR07_TILE_PATTERN_ENTRY " in output
            surface_dump = "MCR07_COURSE_RENDER_TARGET_DUMP=passed" in output
            workspace_dump = "MCR07_TILE_WORKSPACE_DUMP=passed" in output
            lookup_dump = "MCR07_TILE_LOOKUP_DUMP=passed" in output
            not_reached = (
                "MCR07_ENVIRONMENT_RENDER_NOT_REACHED " in output
                or "MCR07_ENVIRONMENT_RENDER_PENDING " in output
            )
            missing_markers = []
            if not frame_capture:
                missing_markers.append("MCR07_ENVIRONMENT_FRAME_CAPTURE ")
            if not (map_entry and tile_entry) and not not_reached:
                missing_markers.append(
                    "MCR07_ENVIRONMENT_RENDER_ENTRY and MCR07_TILE_PATTERN_ENTRY "
                    "or MCR07_ENVIRONMENT_RENDER_NOT_REACHED "
                )
            if map_entry and not surface_dump:
                missing_markers.append("MCR07_COURSE_RENDER_TARGET_DUMP=passed ")
            if tile_entry and not workspace_dump:
                missing_markers.append("MCR07_TILE_WORKSPACE_DUMP=passed ")
            if tile_entry and not lookup_dump:
                missing_markers.append("MCR07_TILE_LOOKUP_DUMP=passed ")
            if missing_markers:
                if result.returncode != 0:
                    raise RuntimeError(
                        f"GDB environment trace exited {result.returncode}; "
                        f"missing markers: {', '.join(missing_markers)}"
                    )
                raise RuntimeError(
                    "GDB detached without completing the course tile trace; "
                    f"missing markers: {', '.join(missing_markers)}"
                )
            if map_entry and tile_entry:
                print(
                    "MCR07_ENVIRONMENT_TRACE_CAPTURE=passed; course tile draw, "
                    "compressed pattern, decoded tile workspace, render lookup, "
                    "rendered target buffer, and isolated frame were recorded"
                )
            else:
                print(
                    "MCR07_ENVIRONMENT_TRACE_CAPTURE=partial; frame was recorded "
                    "after five flips, but FUN_0044bd80 was not entered; see the "
                    "frame-body and caller-site observations"
                )
            if point_query_trace:
                print(
                    "MCR07_POINT_FACE_QUERY=not_observed_before_environment_trace_completed"
                )
            return 0
        if scene_object_trace:
            if "MCR07_PROJECTED_POLYGON_RASTERIZER_CAPTURE=passed" not in output:
                if any(
                    marker in output
                    for marker in (
                        "internal-error:",
                        "No breakpoint number",
                        "Error in sourced command file",
                        "Undefined command",
                    )
                ):
                    raise RuntimeError(
                        "GDB scene-object trace failed before the rasterizer "
                        "entry breakpoint"
                    )
                if "MCR07_PROJECTED_POLYGON_RASTERIZER_ENTRY_CAPTURE=passed" in output:
                    print(
                        "MCR07_PROJECTED_POLYGON_RASTERIZER_CAPTURE=partial; "
                        "the entry target was captured but the return target "
                        "was not reached before the bounded run ended"
                    )
                else:
                    print(
                        "MCR07_PROJECTED_POLYGON_RASTERIZER_CAPTURE=not_observed; "
                        "the scene call ran but no rasterizer entry was reached "
                        "before the bounded run ended"
                    )
                return 0
            required_scene_markers = (
                "MCR07_SCENE_RENDER_CALLSITE_CAPTURE=passed",
                "MCR07_SCENE_TYPE2_LIST_RENDER ",
                "MCR07_PROJECTED_POLYGON_RASTERIZER_ENTRY_CAPTURE=passed",
                "MCR07_RASTER_TARGET_IDENTITY=passed",
                "MCR07_TYPE2_OBJECT_RENDER_RETURN_CAPTURE=passed",
            )
            missing_scene_markers = [
                marker for marker in required_scene_markers if marker not in output
            ]
            if missing_scene_markers:
                raise RuntimeError(
                    "GDB reported a projected-polygon return without required "
                    "bounded target captures: "
                    + ", ".join(missing_scene_markers)
                )
            if result.returncode != 0:
                raise RuntimeError(
                    "GDB projected polygon rasterizer capture exited "
                    f"{result.returncode} after its detach marker"
                )
            if "MCR07_RASTER_FIRST_CHANGED_PIXEL_STORE_CAPTURE" in output:
                store_after_line = next(
                    (
                        line
                        for line in output.splitlines()
                        if line.startswith(
                            "MCR07_RASTER_FIRST_CHANGED_PIXEL_STORE_AFTER "
                        )
                    ),
                    "",
                )
                if "value_matches=1" not in store_after_line:
                    raise RuntimeError(
                        "GDB changed-pixel store did not match the observed "
                        "post-store RGB565 word"
                    )
            print(
                "MCR07_PROJECTED_POLYGON_RASTERIZER_CAPTURE=passed; "
                "the exact type-2 node, its object render return, and target were captured; "
                "GDB detached"
            )
            if "MCR07_RASTER_FIRST_CHANGED_PIXEL_STORE_CAPTURE" in output:
                print(
                    "MCR07_CHANGED_PIXEL_STORE_CAPTURE=passed; one changed word "
                    "and its containing polygon were recorded"
                )
            elif "MCR07_TYPE2_OBJECT_NO_CHANGED_PIXEL_STORE=passed" in output:
                print(
                    "MCR07_CHANGED_PIXEL_STORE_CAPTURE=none; no RGB565 store "
                    "changed a target word in the captured type-2 object call"
                )
            for artifact_path in (
                run_dir / "mcr07-scene-object-descriptor-sets.bin",
                run_dir / "mcr07-selected-projected-descriptors.bin",
                run_dir / "mcr07-projected-polygon-current.bin",
                run_dir / "mcr07-first-changed-polygon.bin",
                run_dir / "mcr07-first-pixel-store-before.rgb565",
                run_dir / "mcr07-first-pixel-store-after.rgb565",
            ):
                if artifact_path.is_file():
                    artifact_path.chmod(0o600)
                    artifact_sha256 = hashlib.sha256(artifact_path.read_bytes()).hexdigest()
                    print(
                        "MCR07_PROJECTED_POLYGON_ARTIFACT "
                        f"path={artifact_path} bytes={artifact_path.stat().st_size} "
                        f"sha256={artifact_sha256}"
                    )
            return 0
        if "MCR06_CALL_ENTRY " not in output or "MCR06_RECT " not in output:
            if result.returncode != 0:
                raise RuntimeError(f"GDB call-entry capture exited {result.returncode}")
            raise RuntimeError("GDB detached without capturing the map-helper entry and rectangle")
        print(
            "MCR06_CALL_ENTRY_CAPTURE=passed; call-entry arguments were recorded "
            "at one helper entry"
        )
        if capture_path.is_file() and capture_path.stat().st_size > 12:
            frame_sha256 = hashlib.sha256(capture_path.read_bytes()).hexdigest()
            print(
                "MCR06_CALL_SCREEN_CAPTURE=passed "
                f"path={capture_path} sha256={frame_sha256}"
            )
        else:
            print("MCR06_CALL_SCREEN_CAPTURE=failed; breakpoint data remains valid")
        if surface_hint is not None:
            dump_line = next(
                (line for line in output.splitlines() if "MCR06_MODE1_SURFACE_DUMP=" in line),
                "",
            )
            dump_fields = {}
            for token in dump_line.split()[1:]:
                if "=" in token:
                    key, value = token.split("=", 1)
                    dump_fields[key] = value
            expected_bytes = int(dump_fields.get("bytes", "0"))
            if (
                "MCR06_MODE1_SURFACE_DUMP=passed" in dump_line
                and expected_bytes > 0
                and surface_dump_path.is_file()
                and surface_dump_path.stat().st_size == expected_bytes
            ):
                surface_dump_path.chmod(0o600)
                dump_sha256 = hashlib.sha256(surface_dump_path.read_bytes()).hexdigest()
                print(
                    "MCR06_MODE1_SURFACE_CAPTURE=passed "
                    f"path={surface_dump_path} sha256={dump_sha256} "
                    f"renderer={surface_hint['renderer_address']} "
                    f"pointer={dump_fields['pointer']} bytes={expected_bytes} "
                    f"width={dump_fields['width']} height={dump_fields['height']} "
                    f"clipped_width={dump_fields['clipped_width']} "
                    f"origin_x={dump_fields['origin_x']} origin_y={dump_fields['origin_y']} "
                    f"source_second={surface_hint['source_capture_second']} "
                    f"source_screenshot_sha256={surface_hint['source_screenshot_sha256']}"
                )
            else:
                print(
                    "MCR06_MODE1_SURFACE_CAPTURE=failed "
                    f"reason={dump_line or 'dump file missing or size mismatch'}"
                )
        post_dump_line = next(
            (
                line
                for line in output.splitlines()
                if "MCR06_POST_413A10_SURFACE_DUMP=" in line
            ),
            "",
        )
        post_dump_fields = {}
        for token in post_dump_line.split()[1:]:
            if "=" in token:
                key, value = token.split("=", 1)
                post_dump_fields[key] = value
        post_expected_bytes = int(post_dump_fields.get("bytes", "0"))
        if (
            "MCR06_POST_413A10_SURFACE_DUMP=passed" in post_dump_line
            and post_expected_bytes > 0
            and post_surface_dump_path.is_file()
            and post_surface_dump_path.stat().st_size == post_expected_bytes
        ):
            post_surface_dump_path.chmod(0o600)
            post_surface_hash = hashlib.sha256(post_surface_dump_path.read_bytes()).hexdigest()
            print(
                "MCR06_POST_413A10_SURFACE_CAPTURE=passed "
                f"path={post_surface_dump_path} sha256={post_surface_hash} "
                f"pointer={post_dump_fields['pointer']} bytes={post_expected_bytes} "
                f"width={post_dump_fields['width']} height={post_dump_fields['height']} "
                f"clipped_width={post_dump_fields['clipped_width']} "
                f"origin_x={post_dump_fields['origin_x']} origin_y={post_dump_fields['origin_y']}"
            )
        else:
            print(
                "MCR06_POST_413A10_SURFACE_CAPTURE=failed "
                f"reason={post_dump_line or 'dump file missing or size mismatch'}"
            )
        for stage, target_path in (
            ("ENTRY", entry_target_dump_path),
            ("POST", post_target_dump_path),
        ):
            dump_line = next(
                (
                    line
                    for line in output.splitlines()
                    if line.startswith(f"MCR06_PROJECTED_FACE_TARGET_{stage}_DUMP=")
                ),
                "",
            )
            dump_fields = {}
            for token in dump_line.split()[1:]:
                if "=" in token:
                    key, value = token.split("=", 1)
                    dump_fields[key] = value
            expected_bytes = int(dump_fields.get("bytes", "0"))
            if (
                "=passed" in dump_line
                and expected_bytes > 0
                and target_path.is_file()
                and target_path.stat().st_size == expected_bytes
            ):
                target_path.chmod(0o600)
                target_hash = hashlib.sha256(target_path.read_bytes()).hexdigest()
                print(
                    f"MCR06_PROJECTED_FACE_TARGET_{stage}_CAPTURE=passed "
                    f"path={target_path} sha256={target_hash} bytes={expected_bytes}"
                )
            else:
                print(
                    f"MCR06_PROJECTED_FACE_TARGET_{stage}_CAPTURE=failed "
                    f"reason={dump_line or 'dump file missing or size mismatch'}"
                )
        if post_capture_path.is_file() and post_capture_path.stat().st_size > 12:
            post_frame_hash = hashlib.sha256(post_capture_path.read_bytes()).hexdigest()
            print(
                "MCR06_POST_413A10_SCREEN_CAPTURE=passed "
                f"path={post_capture_path} sha256={post_frame_hash}"
            )
        else:
            print("MCR06_POST_413A10_SCREEN_CAPTURE=failed")
        if post_flip_capture_path.is_file() and post_flip_capture_path.stat().st_size > 12:
            post_flip_hash = hashlib.sha256(post_flip_capture_path.read_bytes()).hexdigest()
            print(
                "MCR06_DIRECTDRAW_FLIP_FRAME_CAPTURE=passed "
                f"path={post_flip_capture_path} sha256={post_flip_hash}"
            )
        else:
            print("MCR06_DIRECTDRAW_FLIP_FRAME_CAPTURE=failed")
    finally:
        if server.poll() is None:
            server.terminate()
            try:
                server.wait(timeout=3)
            except subprocess.TimeoutExpired:
                server.kill()
                server.wait(timeout=2)
        if server.stdout:
            trailing = server.stdout.read().strip()
            if trailing:
                print("MCR06_WINEDEBUGGER_PROXY", trailing)
        # Keep the private per-run GDB script and output log for diagnosis.
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except subprocess.TimeoutExpired as error:
        raise SystemExit(f"bounded WineDbg call-entry capture timed out: {error}") from error
    except RuntimeError as error:
        raise SystemExit(str(error)) from error
