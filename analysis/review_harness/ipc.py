"""Atomic file-based IPC client communicating with the running game."""

from __future__ import annotations

import json
import os
import time
import uuid
from pathlib import Path
from typing import Any


def _atomic_write_json(path: Path, payload: dict[str, Any]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(path.suffix + ".tmp")
    tmp.write_text(json.dumps(payload) + "\n", encoding="utf-8")
    os.replace(tmp, path)


def send_command(
    session_dir: Path,
    cmd: str,
    *,
    label: str = "",
    timeout_s: float = 3.0,
    poll_interval_s: float = 0.05,
) -> dict[str, Any]:
    """Send an IPC command (`ping`, `snapshot`, `bookmark`) and wait for ack."""
    cmd_dir = session_dir / "commands"
    cmd_dir.mkdir(parents=True, exist_ok=True)
    req_id = f"{int(time.time() * 1000)}_{uuid.uuid4().hex[:6]}"
    req_path = cmd_dir / f"req_{req_id}.json"
    ack_path = cmd_dir / f"ack_{req_id}.json"

    _atomic_write_json(
        req_path,
        {
            "id": req_id,
            "cmd": cmd,
            "label": label,
            "ts_ms": int(time.time() * 1000),
        },
    )

    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        if ack_path.is_file():
            try:
                data = json.loads(ack_path.read_text(encoding="utf-8"))
            except json.JSONDecodeError:
                time.sleep(poll_interval_s)
                continue
            try:
                ack_path.unlink()
            except OSError:
                pass
            return data
        time.sleep(poll_interval_s)

    return {
        "id": req_id,
        "ok": False,
        "cmd": cmd,
        "error": f"timeout waiting for ack after {timeout_s:.1f}s (game may not be running)",
    }
