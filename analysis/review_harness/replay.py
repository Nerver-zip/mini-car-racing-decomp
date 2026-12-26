"""Wrappers for deterministic headless replay and before/after fix verification."""

from __future__ import annotations

import json
import subprocess
from pathlib import Path
from typing import Any

from .catalogue import REPO_ROOT
from .correlator import read_json, read_jsonl

DEFAULT_DAT = REPO_ROOT / "extracted" / "asphalt-duell" / "datfile.dat"


def find_replay_binary(repo_root: Path = REPO_ROOT) -> Path | None:
    for preset in ("release", "dev", "core"):
        p = repo_root / "build" / preset / "mcr_review_replay"
        if p.is_file():
            return p
    return None


def find_league_json(repo_root: Path = REPO_ROOT) -> Path | None:
    for preset in ("release", "dev"):
        base = repo_root / "build" / preset / "assets" / "experimental-league"
        if base.is_dir():
            versions = sorted(p for p in base.iterdir() if p.is_dir() and (p / "league.json").is_file())
            if versions:
                return versions[-1] / "league.json"
    return None


def rebuilt_course(league_json: Path | None, track_id: str) -> Path | None:
    """The course of a track in this build's package. A recording names the one it was made with."""
    if league_json is None or not track_id:
        return None
    course = league_json.parent / f"{track_id}.course"
    if not course.is_file():
        raise RuntimeError(f"{track_id} is not in the package {league_json.parent}: it has left the league or is not built")
    return course


def run_replay(
    attempt_dir: Path,
    *,
    course_file: Path | None = None,
    league_json: Path | None = None,
    dat_path: Path | None = None,
    replay_bin: Path | None = None,
    out_telemetry: Path | None = None,
    out_events: Path | None = None,
) -> dict[str, Any]:
    binary = replay_bin or find_replay_binary()
    if binary is None:
        raise RuntimeError("mcr_review_replay binary not found; build core, dev, or release first")
    meta_path = attempt_dir / "meta.json"
    inputs_path = attempt_dir / "inputs.jsonl"
    if not meta_path.is_file() or not inputs_path.is_file():
        raise RuntimeError(f"attempt missing meta.json or inputs.jsonl: {attempt_dir}")

    cmd = [
        str(binary),
        "--dat",
        str(dat_path or DEFAULT_DAT),
        "--meta",
        str(meta_path),
        "--inputs",
        str(inputs_path),
        "--json",
    ]
    if course_file is not None:
        cmd.extend(["--course-file", str(course_file)])
    if league_json is not None:
        cmd.extend(["--league-json", str(league_json)])
    if out_telemetry is not None:
        cmd.extend(["--out-telemetry", str(out_telemetry)])
    if out_events is not None:
        cmd.extend(["--out-events", str(out_events)])

    proc = subprocess.run(cmd, check=True, capture_output=True, text=True)
    return json.loads(proc.stdout)


def verify_fix(
    session_dir: Path,
    feedback_item: dict[str, Any],
    *,
    course_file: Path | None = None,
    league_json: Path | None = None,
    dat_path: Path | None = None,
    replay_bin: Path | None = None,
    window_half_ticks: int = 360,
) -> dict[str, Any]:
    """Compare original recorded attempt anomalies against a headless replay on a rebuilt track."""
    attempt_rel = str(feedback_item.get("attempt_dir", ""))
    attempt_dir = session_dir / attempt_rel
    orig_meta = read_json(attempt_dir / "meta.json") or {}
    orig_events = read_jsonl(attempt_dir / "events.jsonl")
    orig_summary = orig_meta.get("summary", {})

    league_json = league_json or find_league_json()
    new_result = run_replay(
        attempt_dir,
        course_file=course_file or rebuilt_course(league_json, str(orig_meta.get("track", {}).get("track_id", ""))),
        league_json=league_json,
        dat_path=dat_path,
        replay_bin=replay_bin,
    )
    new_events = list(new_result.get("events", []))
    new_summary = new_result.get("summary", {})

    anchor_tick = int(feedback_item.get("anchor_tick", 0))
    lo = anchor_tick - window_half_ticks
    hi = anchor_tick + window_half_ticks

    def filter_issues(evs: list[dict[str, Any]]) -> list[dict[str, Any]]:
        return [
            e for e in evs
            if lo <= int(e.get("attempt_tick", 0)) <= hi
            and e.get("severity") in ("issue", "warn")
        ]

    before_win = filter_issues(orig_events)
    after_win = filter_issues(new_events)

    metrics = [
        "crashes",
        "hard_wall_hits",
        "landing_jerks",
        "big_air_count",
        "prolonged_occlusion_count",
        "wrong_way_count",
        "shortcut_warning_count",
        "stall_count",
    ]
    metric_diff = {
        k: {
            "before": int(orig_summary.get(k, 0)),
            "after": int(new_summary.get(k, 0)),
            "delta": int(new_summary.get(k, 0)) - int(orig_summary.get(k, 0)),
        }
        for k in metrics
    }
    return {
        "feedback_id": feedback_item.get("id", ""),
        "track_id": feedback_item.get("track_id", ""),
        "attempt_dir": attempt_rel,
        "anchor_tick": anchor_tick,
        "window_ticks": [lo, hi],
        "same_course_digest": new_result.get("matches_recorded_digest"),
        "window_issues_before": [e.get("type") for e in before_win],
        "window_issues_after": [e.get("type") for e in after_win],
        "window_improved": len(after_win) < len(before_win),
        "metric_diff": metric_diff,
        "replay_finished": new_result.get("finished", False),
        "replay_finish_ticks": new_result.get("finish_ticks", 0),
    }
