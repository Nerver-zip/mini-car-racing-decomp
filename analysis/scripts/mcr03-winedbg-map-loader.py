#!/usr/bin/env python3
"""Capture the selected map resource at the pinned parser call boundary."""
from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import socket
import subprocess
import sys
import time


GAME_NAME = "asphaltduell.exe"
MAP_BUILDER_ENTRY = 0x0041DD00
MAP_LOADER_ENTRY = 0x0044C6F0
EXPECTED_EXE_SHA256 = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
CAPTURE_TIMEOUT_SECONDS = 50


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def parse_fields(line: str) -> dict[str, int | str]:
    values: dict[str, int | str] = {}
    for key, raw in re.findall(r"([a-z0-9_]+)=([^\s]+)", line):
        try:
            values[key] = int(raw, 0)
        except ValueError:
            values[key] = raw
    return values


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


def gdb_commands(port: int, frame_path: Path) -> str:
    frame_argument = f'"ppm:{frame_path}"'
    return f"""set pagination off
set confirm off
target remote localhost:{port}
handle SIGSEGV nostop noprint nopass
break *0x{MAP_LOADER_ENTRY:08x}
commands 1
silent
set $mcr06_map_this = $ecx
set $mcr06_owner = $mcr06_map_this - 0x44c0
set $mcr06_resource_id = *(unsigned int *)($mcr06_owner + 0x414b0)
set $mcr06_payload = *(unsigned int *)($esp + 4)
set $mcr06_return = *(unsigned int *)$esp
printf \"MCR06_MAP_LOADER_ENTRY eip=%#x owner=%#x selected_resource_id=%u expected_map_this=%#x this=%#x payload=%#x return_address=%#x\\n\", $eip, $mcr06_owner, $mcr06_resource_id, $mcr06_owner + 0x44c0, $mcr06_map_this, $mcr06_payload, $mcr06_return
if $mcr06_payload >= 0x10000 && $mcr06_payload < 0x4000000
printf \"MCR06_MAP_LOADER_HEADER payload=%#x d0=%#x d1=%#x d2=%#x d3=%#x d4=%#x d5=%#x d6=%#x d7=%#x\\n\", $mcr06_payload, *(unsigned int *)$mcr06_payload, *(unsigned int *)($mcr06_payload + 4), *(unsigned int *)($mcr06_payload + 8), *(unsigned int *)($mcr06_payload + 12), *(unsigned int *)($mcr06_payload + 16), *(unsigned int *)($mcr06_payload + 20), *(unsigned int *)($mcr06_payload + 24), *(unsigned int *)($mcr06_payload + 28)
end
shell timeout --signal=TERM --kill-after=1s 5s import -window root -depth 8 {frame_argument}
disable 1
detach
quit
end
continue
"""


def main() -> int:
    if len(sys.argv) != 2 or not re.fullmatch(r"[0-9a-f]{64}", sys.argv[1]):
        raise SystemExit("usage: mcr03-winedbg-map-loader.py EXPECTED_EXE_SHA256")
    if sys.argv[1] != EXPECTED_EXE_SHA256:
        raise SystemExit("requested executable hash is not the canonical pinned build")

    if not re.fullmatch(r":[0-9]+", os.environ.get("DISPLAY", "")):
        raise SystemExit("expected the runner's private numbered X11 display")
    authority = os.environ.get("XAUTHORITY", "")
    run_dir_value = os.environ.get("MCR03_RUN_DIR", "")
    if not authority or not os.path.isfile(authority):
        raise SystemExit("expected the runner's isolated Xauthority file")
    if not os.environ.get("WINEPREFIX") or not run_dir_value:
        raise SystemExit("expected the dedicated Wine prefix and per-run directory")

    run_dir = Path(run_dir_value)
    frame_path = run_dir / "map-loader-entry-frame.ppm"
    json_path = run_dir / "runtime-map-loader-entry.json"
    gdb_log_path = run_dir / "map-loader-entry-gdb.log"
    frame_path.unlink(missing_ok=True)
    gdb_log_path.unlink(missing_ok=True)

    winedbg = shutil.which("winedbg")
    gdb = shutil.which("gdb")
    if winedbg is None or gdb is None:
        raise RuntimeError("winedbg and gdb are required for map-loader capture")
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
    commands_path = run_dir / "tmp" / "mcr06-map-loader.gdb"
    commands_path.write_text(gdb_commands(port, frame_path), encoding="utf-8")
    commands_path.chmod(0o600)
    time.sleep(0.25)
    if server.poll() is not None:
        server_output = server.stdout.read() if server.stdout else ""
        raise RuntimeError(
            f"WineDbg GDB proxy exited before attach ({server.returncode}): {server_output.strip()}"
        )

    output = ""
    status = "not_captured"
    try:
        try:
            result = run_command(
                [gdb, "-q", "-nx", "-batch", "-x", str(commands_path)],
                CAPTURE_TIMEOUT_SECONDS,
            )
            output = result.stdout + result.stderr
            gdb_log_path.write_text(output, encoding="utf-8", errors="replace")
            print("MCR06_GDB_MAP_LOADER_CAPTURE_BEGIN")
            print(output.rstrip())
            print("MCR06_GDB_MAP_LOADER_CAPTURE_END")
            if result.returncode == 0 and all(
                marker in output
                for marker in ("MCR06_MAP_LOADER_ENTRY ",)
            ):
                status = "captured"
        except subprocess.TimeoutExpired as error:
            stdout = error.stdout or ""
            stderr = error.stderr or ""
            output = "".join(
                part.decode(errors="replace") if isinstance(part, bytes) else part
                for part in (stdout, stderr)
            )
            gdb_log_path.write_text(output, encoding="utf-8", errors="replace")
            print("MCR06_GDB_MAP_LOADER_CAPTURE_TIMEOUT")
            if output:
                print(output.rstrip())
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
        commands_path.unlink(missing_ok=True)

    lines = output.splitlines()
    summary_lines = [
        line.strip()
        for line in lines
        if line.startswith(
            (
                "MCR06_MAP_BUILDER_ENTRY ",
                "MCR06_MAP_LOADER_ENTRY ",
                "MCR06_MAP_LOADER_HEADER ",
            )
        )
    ]
    loader_line = next(
        (line for line in summary_lines if line.startswith("MCR06_MAP_LOADER_ENTRY ")),
        None,
    )
    header_line = next(
        (line for line in summary_lines if line.startswith("MCR06_MAP_LOADER_HEADER ")),
        None,
    )
    report = {
        "schema": "mcr06-map-loader-entry.v1",
        "status": status,
        "canonical_executable_sha256": EXPECTED_EXE_SHA256,
        "capture_boundary": "WineDbg/GDB at FUN_0044c6f0 entry; owner is derived from this - 0x44c0",
        "addresses": {
            "selected_resource_owner_entry": "0x41dd00",
            "map_parser_entry": "0x44c6f0",
        },
        "observed_builder_entry": None,
        "observed_loader_entry": parse_fields(loader_line) if loader_line else None,
        "observed_loader_header": parse_fields(header_line) if header_line else None,
        "static_field_relationships": {
            "selected_resource_id": "owner + 0x414b0, read at the FUN_0044c6f0 entry after deriving owner from this - 0x44c0",
            "map_object": "owner + 0x44c0, passed as FUN_0044c6f0 this",
            "resource_buffer": "owner + 0x16c4, passed as FUN_0044c6f0 param_1",
        },
        "movement_input_sent": False,
        "race_start_gate_required": False,
        "summary_lines": summary_lines,
        "gdb_log": {
            "path": gdb_log_path.name,
            "sha256": sha256(gdb_log_path.read_bytes()) if gdb_log_path.is_file() else None,
        },
        "breakpoint_frame": {
            "path": frame_path.name,
            "sha256": sha256(frame_path.read_bytes()) if frame_path.is_file() else None,
            "status": "captured" if frame_path.is_file() else "not_captured",
        },
    }
    json_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"MCR06_MAP_LOADER_CAPTURE_STATUS={status}")
    print(f"MCR06_MAP_LOADER_REPORT={json_path}")
    return 0 if status == "captured" else 3


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except subprocess.TimeoutExpired as error:
        raise SystemExit(f"bounded WineDbg map-loader capture timed out: {error}") from error
    except RuntimeError as error:
        raise SystemExit(str(error)) from error
