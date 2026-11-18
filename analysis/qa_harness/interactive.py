"""Interactive paused Wine race controller for step-by-step agent QA play."""

from __future__ import annotations

import json
import os
import signal
import subprocess
import time
from pathlib import Path

from .comparator import compare_runs, ppm_to_png
from .native_adapter import run_native_replay
from .scenario import build_zeitfahren_clicks, write_shim_config
from .telemetry import (
    filter_sim_records,
    load_telemetry_bin,
    names_to_mask,
    telemetry_to_mcrtrace,
    telemetry_to_original_replay,
)

REPO_ROOT = Path(__file__).resolve().parents[2]
RUNNER_SCRIPT = REPO_ROOT / "analysis" / "scripts" / "run-mcr03-wine.sh"


def parse_step_state(path: Path) -> dict[str, str]:
    if not path.is_file():
        return {}
    out: dict[str, str] = {}
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        if "=" in line:
            k, v = line.split("=", 1)
            out[k.strip()] = v.strip()
    return out


def is_pid_alive(pid: int) -> bool:
    if pid <= 0:
        return False
    try:
        os.kill(pid, 0)
        return True
    except ProcessLookupError:
        return False
    except PermissionError:
        return True


def write_step_cmd_atomic(qa_io_dir: Path, seq: int, cmd: str, *, ticks: int = 0, mask: int = 0) -> None:
    tmp_path = qa_io_dir / "step_cmd.tmp"
    final_path = qa_io_dir / "step_cmd.txt"
    payload = [f"SEQ={seq}", f"CMD={cmd}"]
    if cmd == "STEP":
        payload.append(f"TICKS={ticks}")
        payload.append(f"MASK=0x{mask:02x}")
    tmp_path.write_text("\n".join(payload) + "\n", encoding="utf-8")
    os.replace(tmp_path, final_path)


def wait_for_paused_state(
    state_path: Path,
    *,
    expected_min_seq: int,
    timeout_s: float,
    pid: int | None = None,
) -> dict[str, str]:
    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        st = parse_step_state(state_path)
        seq = int(st.get("CMD_SEQ", "0")) if st.get("CMD_SEQ", "").isdigit() else 0
        if st.get("STATE") == "PAUSED" and seq >= expected_min_seq:
            return st
        if st.get("STATE") in ("DONE", "STOPPED", "RACE_ENDED", "MAX_STEPS"):
            return st
        if pid is not None and not is_pid_alive(pid):
            st = parse_step_state(state_path)
            raise RuntimeError(
                f"Interactive Wine session pid={pid} exited unexpectedly (last state={st})"
            )
        time.sleep(0.05)
    raise TimeoutError(
        f"Timed out after {timeout_s}s waiting for PAUSED with CMD_SEQ>={expected_min_seq} "
        f"(last={parse_step_state(state_path)})"
    )


def build_runner_command(
    *,
    iso_mount: Path,
    config_path: Path,
    qa_io_dir: Path,
    course: int,
    model: int,
    capture_delay_s: int,
) -> list[str]:
    clicks, _start_sec = build_zeitfahren_clicks(course, model)
    cmd = [
        "bash",
        str(RUNNER_SCRIPT),
        "--qa-shim-config",
        str(config_path),
        "--qa-io-dir",
        str(qa_io_dir),
        "--skip-trailer-after",
        "60",
    ]
    for sec, x, y in clicks:
        cmd.extend(["--click-after", str(sec), str(x), str(y)])
    cmd.append(str(iso_mount))
    _ = capture_delay_s
    return cmd


def start_session(
    *,
    session_dir: Path,
    iso_mount: Path,
    course: int = 0,
    model: int = 2,
    variant: int = 8,
    render_stride: int = 1,
    session_timeout_s: int = 600,
    ready_timeout_s: float = 260.0,
    viewer_path: Path | None = None,
) -> dict:
    session_dir.mkdir(parents=True, exist_ok=True)
    qa_io_dir = session_dir / "qa-io"
    qa_io_dir.mkdir(parents=True, exist_ok=True)
    config_path = session_dir / "interactive_config.txt"
    write_shim_config(
        config_path,
        mode="interactive",
        render_stride=render_stride,
        max_total_steps=30000,
        pause_at_start=True,
    )
    _, start_sec = build_zeitfahren_clicks(course, model)
    capture_delay = start_sec + 8
    cmd = build_runner_command(
        iso_mount=iso_mount,
        config_path=config_path,
        qa_io_dir=qa_io_dir,
        course=course,
        model=model,
        capture_delay_s=capture_delay,
    )
    env = dict(os.environ)
    env["MCR03_TIMEOUT_SECONDS"] = str(session_timeout_s)
    env["MCR03_CAPTURE_SCREEN"] = "1"
    env["MCR03_CAPTURE_DELAY_SECONDS"] = str(capture_delay)

    stdout_log = session_dir / "runner_stdout.log"
    stderr_log = session_dir / "runner_stderr.log"
    out_f = stdout_log.open("w", encoding="utf-8")
    err_f = stderr_log.open("w", encoding="utf-8")
    proc = subprocess.Popen(
        cmd,
        cwd=str(REPO_ROOT),
        env=env,
        stdout=out_f,
        stderr=err_f,
        start_new_session=True,
    )
    meta = {
        "pid": proc.pid,
        "session_dir": str(session_dir),
        "qa_io_dir": str(qa_io_dir),
        "iso_mount": str(iso_mount),
        "course": course,
        "model": model,
        "variant": variant,
        "cmd_seq": 0,
        "viewer_path": str(viewer_path) if viewer_path else None,
    }
    meta_path = session_dir / "session.json"
    meta_path.write_text(json.dumps(meta, indent=2) + "\n", encoding="utf-8")

    try:
        state = wait_for_paused_state(
            qa_io_dir / "step_state.txt",
            expected_min_seq=0,
            timeout_s=ready_timeout_s,
            pid=proc.pid,
        )
    except Exception:
        try:
            os.killpg(proc.pid, signal.SIGTERM)
        except OSError:
            pass
        raise

    last_sim = state.get("LAST_SIM_TICK")
    png_path = None
    if last_sim and last_sim.isdigit():
        ppm = qa_io_dir / "frames" / f"frame_{int(last_sim):06d}.ppm"
        if ppm.is_file():
            png_path = session_dir / f"frame_{int(last_sim):06d}.png"
            ppm_to_png(ppm, png_path)

    return {
        "session": meta,
        "state": state,
        "frame_png": str(png_path) if png_path else None,
    }


def load_session_meta(session_dir: Path) -> dict:
    meta_path = session_dir / "session.json"
    if not meta_path.is_file():
        raise FileNotFoundError(f"Interactive session metadata not found: {meta_path}")
    return json.loads(meta_path.read_text(encoding="utf-8"))


def status_session(session_dir: Path) -> dict:
    meta = load_session_meta(session_dir)
    qa_io_dir = Path(meta["qa_io_dir"])
    state = parse_step_state(qa_io_dir / "step_state.txt")
    frames = sorted(p.name for p in (qa_io_dir / "frames").glob("frame_*.ppm"))
    telem_bin = qa_io_dir / "telemetry.bin"
    record_count = telem_bin.stat().st_size // 256 if telem_bin.is_file() else 0
    return {
        "alive": is_pid_alive(int(meta["pid"])),
        "pid": meta["pid"],
        "cmd_seq": meta["cmd_seq"],
        "state": state,
        "telemetry_records": record_count,
        "frames": frames,
    }


def step_session(
    *,
    session_dir: Path,
    ticks: int,
    keys: str = "",
    compare_native: bool = False,
    native_backend: str = "auto",
    allow_false_start: bool = False,
    step_timeout_s: float = 60.0,
) -> dict:
    meta = load_session_meta(session_dir)
    qa_io_dir = Path(meta["qa_io_dir"])
    pid = int(meta["pid"])
    next_seq = int(meta["cmd_seq"]) + 1
    mask = names_to_mask(keys)

    write_step_cmd_atomic(qa_io_dir, next_seq, "STEP", ticks=ticks, mask=mask)
    meta["cmd_seq"] = next_seq
    (session_dir / "session.json").write_text(
        json.dumps(meta, indent=2) + "\n", encoding="utf-8"
    )

    state = wait_for_paused_state(
        qa_io_dir / "step_state.txt",
        expected_min_seq=next_seq,
        timeout_s=step_timeout_s,
        pid=pid,
    )

    frame_png = None
    last_sim = state.get("LAST_SIM_TICK")
    sim_tick_int = int(last_sim) if last_sim and last_sim.isdigit() else None
    if sim_tick_int is not None:
        ppm = qa_io_dir / "frames" / f"frame_{sim_tick_int:06d}.ppm"
        if ppm.is_file():
            png = session_dir / f"frame_{sim_tick_int:06d}.png"
            ppm_to_png(ppm, png)
            frame_png = str(png)

    diff_summary = None
    if compare_native and (qa_io_dir / "telemetry.bin").is_file():
        all_recs = load_telemetry_bin(qa_io_dir / "telemetry.bin")
        sim_recs = filter_sim_records(all_recs)
        if sim_recs:
            step_cmp_dir = session_dir / f"compare_seq_{next_seq:04d}"
            step_cmp_dir.mkdir(parents=True, exist_ok=True)
            course = int(meta["course"])
            model = int(meta["model"])
            variant = int(meta["variant"])
            dat_path = REPO_ROOT / "extracted" / "asphalt-duell" / "datfile.dat"
            if dat_path.is_file():
                trace_path = step_cmp_dir / "replay_original.mcrtrace"
                trace_path.write_text(
                    telemetry_to_original_replay(
                        sim_recs,
                        dat_source=dat_path,
                        course=course,
                        model=model,
                        variant=variant,
                    ),
                    encoding="utf-8",
                )
            else:
                trace_path = step_cmp_dir / "replay.mcrtrace"
                trace_path.write_text(telemetry_to_mcrtrace(sim_recs), encoding="utf-8")
            cap_ticks = [sim_tick_int] if sim_tick_int is not None else []
            viewer = Path(meta["viewer_path"]) if meta.get("viewer_path") else None
            nat = run_native_replay(
                trace_path,
                step_cmp_dir / "native",
                course=course,
                model=model,
                variant=variant,
                capture_ticks=[t + 1 for t in cap_ticks],
                viewer_path=viewer,
                dat_path=dat_path if dat_path.is_file() else None,
                backend=native_backend,
            )
            diff_summary = compare_runs(
                sim_recs,
                nat.records,
                orig_frames_dir=qa_io_dir / "frames",
                native_frames_dir=step_cmp_dir / "native" / "frames",
                out_dir=step_cmp_dir,
                native_mode=nat.mode,
                native_schema=nat.schema,
                native_note=nat.note,
                expected_ticks=len(sim_recs),
                all_original_records=all_recs,
                allow_false_start=allow_false_start,
            )

    return {
        "cmd_seq": next_seq,
        "ticks": ticks,
        "keys": keys,
        "mask_hex": f"0x{mask:02x}",
        "state": state,
        "frame_png": frame_png,
        "diff": diff_summary,
    }


def stop_session(session_dir: Path, *, wait_s: float = 30.0) -> dict:
    meta = load_session_meta(session_dir)
    qa_io_dir = Path(meta["qa_io_dir"])
    pid = int(meta["pid"])
    next_seq = int(meta["cmd_seq"]) + 1
    meta["cmd_seq"] = next_seq
    (session_dir / "session.json").write_text(
        json.dumps(meta, indent=2) + "\n", encoding="utf-8"
    )

    if is_pid_alive(pid):
        write_step_cmd_atomic(qa_io_dir, next_seq, "STOP")
        deadline = time.monotonic() + wait_s
        while time.monotonic() < deadline and is_pid_alive(pid):
            time.sleep(0.1)
        if is_pid_alive(pid):
            try:
                os.killpg(pid, signal.SIGTERM)
            except OSError:
                try:
                    os.kill(pid, signal.SIGTERM)
                except OSError:
                    pass
            time.sleep(0.5)

    state = parse_step_state(qa_io_dir / "step_state.txt")
    telem_path = qa_io_dir / "telemetry.bin"
    sim_count = len(filter_sim_records(load_telemetry_bin(telem_path))) if telem_path.is_file() else 0
    return {
        "stopped": not is_pid_alive(pid),
        "pid": pid,
        "sim_records": sim_count,
        "state": state,
    }
