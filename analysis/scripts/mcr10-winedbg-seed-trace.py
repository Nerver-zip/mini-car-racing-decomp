#!/usr/bin/env python3
"""Run the MCR-10 seed trace inside the isolated Wine/Xvfb namespace."""
from __future__ import annotations

import hashlib
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import time
from pathlib import Path

import capture_mcr10_start_state as probe


def find_game_wpid(
    winedbg: str,
    timeout_seconds: float = 12.0,
    wine_log_path: Path | None = None,
) -> tuple[str, str]:
    if wine_log_path is not None:
        log_deadline = time.monotonic() + timeout_seconds
        while time.monotonic() < log_deadline:
            try:
                lines = wine_log_path.read_text(
                    encoding="utf-8", errors="replace").splitlines()
            except OSError:
                lines = []
            matches = []
            for line in lines:
                if ("ntcreateuserprocess" not in line.lower()
                        or "asphaltduell.exe" not in line.lower()):
                    continue
                match = re.search(
                    r"\bpid\s+([0-9a-fA-F]{4,8})\s+tid\b", line,
                    re.IGNORECASE,
                )
                if match:
                    matches.append((match.group(1), line.strip()))
            process_ids = {match[0].lower() for match in matches}
            if len(process_ids) == 1:
                return next(match for match in reversed(matches)
                            if match[0].lower() in process_ids)
            if len(process_ids) > 1:
                raise RuntimeError(
                    "Wine's process log listed multiple AsphaltDuell.exe PIDs: "
                    f"{matches[-4:]}"
                )
            time.sleep(0.05)

    deadline = time.monotonic() + timeout_seconds
    listing = ""
    last_exit: int | str = "not started"
    first_attempt = True
    while first_attempt or time.monotonic() < deadline:
        first_attempt = False
        remaining = max(0.1, deadline - time.monotonic())
        try:
            result = subprocess.run(
                [winedbg, "--command", "info proc"],
                check=False,
                capture_output=True,
                text=True,
                timeout=min(3.0, remaining),
            )
        except subprocess.TimeoutExpired as error:
            listing = str(error)
            last_exit = "timeout"
            if time.monotonic() >= deadline:
                break
            time.sleep(min(0.25, max(0.0, deadline - time.monotonic())))
            continue

        listing = result.stdout + result.stderr
        last_exit = result.returncode
        if result.returncode == 0:
            matches = []
            for line in listing.splitlines():
                if "asphaltduell.exe" not in line.lower():
                    continue
                match = re.search(
                    r"(?<![A-Za-z0-9])(?:0x)?([0-9a-fA-F]{4,8})(?![A-Za-z0-9])",
                    line,
                )
                if match:
                    matches.append((match.group(1), line.strip()))
            if len(matches) == 1:
                return matches[0]
            if len(matches) > 1:
                raise RuntimeError(
                    "WineDbg listed multiple AsphaltDuell.exe processes: "
                    f"{listing[-1200:]}"
                )
        if time.monotonic() >= deadline:
            break
        time.sleep(min(0.25, max(0.0, deadline - time.monotonic())))

    raise RuntimeError(
        "WineDbg did not resolve exactly one AsphaltDuell.exe process inside "
        f"the isolated runner within {timeout_seconds:g}s (last exit={last_exit}): "
        f"{listing[-1200:]}"
    )


def write_metadata(path: Path, metadata: dict[str, object]) -> None:
    path.write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")
    path.chmod(0o600)


def run_trace() -> dict[str, object]:
    run_dir = Path(os.environ["MCR03_RUN_DIR"]).resolve()
    if not run_dir.is_dir():
        raise RuntimeError(f"MCR03_RUN_DIR is not a directory: {run_dir}")
    winedbg = shutil.which("winedbg")
    gdb = shutil.which("gdb")
    if winedbg is None or gdb is None:
        raise RuntimeError("winedbg and gdb are required for the seed-boundary trace")

    metadata_path = run_dir / "mcr10-seed-boundary-metadata.json"
    gdb_log_path = run_dir / "mcr10-seed-boundary-gdb.log"
    commands_path = run_dir / "tmp" / "mcr10-seed-boundary.gdb"
    server: subprocess.Popen[str] | None = None
    metadata: dict[str, object] = {
        "status": "running",
        "debug_namespace": "isolated-bubblewrap-runner",
        "gdb_log": gdb_log_path.name,
    }
    try:
        wine_pid, process_line = find_game_wpid(
            winedbg, wine_log_path=run_dir / "wine.log")
        metadata["winedbg_process_id"] = wine_pid
        metadata["winedbg_process_line"] = process_line
        with socket.socket() as port_probe:
            port_probe.bind(("127.0.0.1", 0))
            port = port_probe.getsockname()[1]
        metadata["gdb_remote_port"] = port

        commands = probe.seed_trace_gdb_commands(port)
        command_hash = hashlib.sha256(commands.encode("utf-8")).hexdigest()
        metadata["gdb_command_sha256"] = command_hash
        commands_path.write_text(commands, encoding="utf-8")
        commands_path.chmod(0o600)

        server = subprocess.Popen(
            [winedbg, "--gdb", "--no-start", "--port", str(port), f"0x{wine_pid}"],
            stdin=subprocess.DEVNULL,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            bufsize=1,
        )
        time.sleep(0.25)
        if server.poll() is not None:
            server_output = server.stdout.read() if server.stdout else ""
            raise RuntimeError(
                f"WineDbg GDB proxy exited before attach ({server.returncode}): "
                f"{server_output[-1200:]}"
            )

        with gdb_log_path.open("w", encoding="utf-8") as gdb_log:
            result = subprocess.run(
                [gdb, "--quiet", "--nx", "--batch", "--command", str(commands_path)],
                check=False,
                stdout=gdb_log,
                stderr=subprocess.STDOUT,
                text=True,
                timeout=150,
            )
        output = gdb_log_path.read_text(encoding="utf-8", errors="replace")
        missing = probe.validate_seed_trace_output(output)
        metadata["gdb_returncode"] = result.returncode
        metadata["required_markers_missing"] = missing
        if result.returncode != 0 or missing:
            raise RuntimeError(
                f"GDB trace failed (exit={result.returncode}, missing={missing}); "
                f"see {gdb_log_path}"
            )
        metadata["status"] = "complete"
        return metadata
    except BaseException as error:
        metadata["status"] = "failed"
        metadata["error"] = str(error)
        raise
    finally:
        write_metadata(metadata_path, metadata)
        if server is not None and server.poll() is None:
            server.terminate()
            try:
                server.wait(timeout=5)
            except subprocess.TimeoutExpired:
                server.kill()
                server.wait()


def main() -> int:
    print("MCR10_TRACE_HELPER_STARTED=1", flush=True)
    try:
        metadata = run_trace()
    except Exception as error:
        print(f"MCR10_TRACE_HELPER_ERROR={error}", file=sys.stderr)
        return 1
    print(
        "MCR10_TRACE_HELPER_COMPLETE=1 "
        f"wpid={metadata['winedbg_process_id']} "
        f"port={metadata['gdb_remote_port']} "
        f"gdb_command_sha256={metadata['gdb_command_sha256']}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
